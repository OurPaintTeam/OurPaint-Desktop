#include "GlyphAtlas.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace render {

namespace {
struct ScopedTextureBinding {
    GLenum target;
    GLint prevBinding = 0;

    ScopedTextureBinding(GLenum target, GLuint newTexture) : target(target) {
        GLenum query = 0;
        switch (target) {
            case GL_TEXTURE_2D:
                query = GL_TEXTURE_BINDING_2D;
                break;
            case GL_TEXTURE_2D_ARRAY:
                query = GL_TEXTURE_BINDING_2D_ARRAY;
                break;
        }
        glGetIntegerv(query, &prevBinding);
        glBindTexture(target, newTexture);
    }

    ~ScopedTextureBinding() {
        glBindTexture(target, static_cast<GLuint>(prevBinding));
    }

    ScopedTextureBinding(const ScopedTextureBinding&) = delete;
    ScopedTextureBinding& operator=(const ScopedTextureBinding&) = delete;
};

struct ScopedPixelStorei {
    GLenum pname;
    GLint prevValue = 0;

    ScopedPixelStorei(GLenum pname, GLint newValue) : pname(pname) {
        glGetIntegerv(pname, &prevValue);
        glPixelStorei(pname, newValue);
    }

    ~ScopedPixelStorei() {
        glPixelStorei(pname, prevValue);
    }

    ScopedPixelStorei(const ScopedPixelStorei&) = delete;
    ScopedPixelStorei& operator=(const ScopedPixelStorei&) = delete;
};

}

AtlasStatus GlyphAtlas::init() {
    shutdown();

    while (glGetError() != GL_NO_ERROR) {}

    GLint maxSize{};
    GLint maxLayers{};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &maxLayers);
    if (kAtlasWidth > maxSize || kAtlasHeight > maxSize || kPageCount > maxLayers) {
        return AtlasStatus::NotInitialized;
    }

    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    glTexImage3D(
        GL_TEXTURE_2D_ARRAY,
        0,
        GL_R8,
        kAtlasWidth,
        kAtlasHeight,
        kPageCount,
        0,
        GL_RED,
        GL_UNSIGNED_BYTE,
        nullptr
    );

    if (texture_ == 0 || glGetError() != GL_NO_ERROR) {
        shutdown();
        return AtlasStatus::NotInitialized;
    }

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    ++generation_;
    return AtlasStatus::Success;
}

void GlyphAtlas::shutdown() {
    if (texture_ != 0) {
        glDeleteTextures(1, &texture_);
        texture_ = 0;
        clear();
    }
}

void GlyphAtlas::clear() {
    pages_.fill({});
    entries_.clear();
    ++generation_;
}

AtlasStatus GlyphAtlas::prepare(std::span<const GlyphKey> keys, text::TextSystem& textSystem) {
    auto status = tryPrepare(keys, textSystem);

    if (status != AtlasStatus::NoSpace) {
        return status;
    }

    clear();

    return tryPrepare(keys, textSystem);
}

AtlasStatus GlyphAtlas::tryPrepare(std::span<const GlyphKey> keys, text::TextSystem& textSystem) {
    if (texture_ == 0) {
        return AtlasStatus::NotInitialized;
    }

    ScopedTextureBinding textureGuard(GL_TEXTURE_2D_ARRAY, texture_);
    ScopedPixelStorei unpackGuard(GL_UNPACK_ALIGNMENT, 1);

    for (const auto& key : keys) {
        if (entries_.contains(key)) {
            continue;
        }

        auto res = textSystem.rasterizeGlyph(key.glyphId, key.pixelHeight);
        if (!res) {
            return AtlasStatus::RasterizationFailed;
        }
        auto& bitmap = res.value();

        if (bitmap.width == 0 || bitmap.height == 0) {
            entries_[key] = GlyphAtlasEntry{
                0, {0.0f, 0.0f}, {0.0f, 0.0f},
                bitmap.bitmapLeft, bitmap.bitmapTop,
                0, 0
            };
            ++generation_;
            continue;
        }

        if (bitmap.width > kAtlasWidth - 2 * kPadding || bitmap.height > kAtlasHeight - 2 * kPadding) {
            return AtlasStatus::GlyphTooLarge;
        }

        std::optional<AtlasRect> atlasRect;
        unsigned int pageIndex{};
        for (; pageIndex < kPageCount; pageIndex++) {
            atlasRect = allocateRect(pages_[pageIndex], bitmap.width, bitmap.height);
            if (atlasRect) {
                break;
            }
        }
        if (!atlasRect) {
            return AtlasStatus::NoSpace;
        }
        auto& rect = atlasRect.value();

        const int pw = rect.width;   // width  + 2*kPadding
        const int ph = rect.height;  // height + 2*kPadding

        std::vector<uint8_t> padded(static_cast<size_t>(pw) * ph, 0);
        for (int y = 0; y < bitmap.height; ++y) {
            const uint8_t* src = bitmap.pixels.data() + static_cast<size_t>(y) * bitmap.width;
            uint8_t*       dst = padded.data() + static_cast<size_t>(y + kPadding) * pw + kPadding;
            std::memcpy(dst, src, bitmap.width);
        }

        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        glTexSubImage3D(
            GL_TEXTURE_2D_ARRAY,
            0,
            rect.x,
            rect.y,
            pageIndex,
            pw,
            ph,
            1,
            GL_RED,
            GL_UNSIGNED_BYTE,
            padded.data()
        );

        float u0 = float(rect.x + kPadding) / kAtlasWidth;
        float v0 = float(rect.y + kPadding) / kAtlasHeight;
        float u1 = float(rect.x + kPadding + bitmap.width) / kAtlasWidth;
        float v1 = float(rect.y + kPadding + bitmap.height) / kAtlasHeight;

        entries_[key] = GlyphAtlasEntry{
            pageIndex,
            {u0, v0}, {u1, v1},
            bitmap.bitmapLeft, bitmap.bitmapTop,
            bitmap.width, bitmap.height
        };
        ++generation_;
    }

    return AtlasStatus::Success;
}

const GlyphAtlasEntry* GlyphAtlas::find(GlyphKey key) const {
    const auto it = entries_.find(key);
    if (it == entries_.end()) {
        return nullptr;
    }
    return &(it->second);
}

GLuint GlyphAtlas::texture() const {
    return texture_;
}

std::uint64_t GlyphAtlas::generation() const {
    return generation_;
}

std::optional<AtlasRect> GlyphAtlas::allocateRect(AtlasPage& page, int width, int height) {
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }

    const int w = width + 2 * kPadding;
    const int h = height + 2 * kPadding;
    if (w > kAtlasWidth || h > kAtlasHeight) {
        return std::nullopt;
    }

    AtlasPage next = page;

    if (next.cursorX + w > kAtlasWidth) {
        next.cursorX = 0;
        next.cursorY += next.rowHeight;
        next.rowHeight = 0;
    }

    if (next.cursorY + h > kAtlasHeight) {
        return std::nullopt;
    }

    AtlasRect rect{ next.cursorX, next.cursorY, w, h };

    next.cursorX += w;
    next.rowHeight = std::max(next.rowHeight, h);

    page = next;
    return rect;
}

bool GlyphAtlas::debugDumpPageToPGM(std::uint32_t pageIndex, const std::string& path) const {
    if (texture_ == 0 || pageIndex >= kPageCount) {
        return false;
    }

    ScopedTextureBinding textureGuard(GL_TEXTURE_2D_ARRAY, texture_);
    ScopedPixelStorei unpackGuard(GL_UNPACK_ALIGNMENT, 1);

    // glGetTexImage on GL_TEXTURE_2D_ARRAY always reads every layer in one
    // call — there is no per-layer entry point. Buffer layout is
    //   [layer0][layer1]...[layerN-1],
    // each layer being kAtlasWidth * kAtlasHeight R8 bytes, rows bottom-to-top
    // (row 0 at V=0).
    const std::size_t layerSize = std::size_t(kAtlasWidth) * std::size_t(kAtlasHeight);
    std::vector<std::uint8_t> all(layerSize * std::size_t(kPageCount));

    while (glGetError() != GL_NO_ERROR) {}
    glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RED, GL_UNSIGNED_BYTE, all.data());
    const GLenum err = glGetError();

    if (err != GL_NO_ERROR) {
        return false;
    }

    const std::uint8_t* pageData = all.data() + std::size_t(pageIndex) * layerSize;

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "P5\n" << kAtlasWidth << ' ' << kAtlasHeight << "\n255\n";

    out.write(
        reinterpret_cast<const char*>(pageData),
        static_cast<std::streamsize>(layerSize)
    );

    return static_cast<bool>(out);
}

}  // namespace render

