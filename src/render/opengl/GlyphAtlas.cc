#include "GlyphAtlas.h"

#include <fstream>
#include <string>
#include <vector>

namespace render {

bool GlyphAtlas::init() {
    shutdown();

    while (glGetError() != GL_NO_ERROR) {}

    GLint maxSize{};
    GLint maxLayers{};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &maxLayers);
    if (kAtlasWidth > maxSize || kAtlasHeight > maxSize || kPageCount > maxLayers) {
        return false;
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
        return false;
    }

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    ++generation_;
    return true;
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

bool GlyphAtlas::prepare(std::span<const GlyphKey> keys, text::TextSystem& textSystem) {
    if (texture_ == 0) {
        return false;
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);

    for (const auto& key : keys) {
        if (entries_.contains(key)) {
            continue;
        }

        auto res = textSystem.rasterizeGlyph(key.glyphId, key.pixelHeight);
        if (!res) {
            return false;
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

        std::optional<AtlasRect> atlasRect;
        unsigned int pageIndex{};
        for (; pageIndex < kPageCount; pageIndex++) {
            atlasRect = allocateRect(pages_[pageIndex], bitmap.width, bitmap.height);
            if (atlasRect) {
                break;
            }
        }
        if (!atlasRect) {
            return false;
        }
        auto& rect = atlasRect.value();

        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        glTexSubImage3D(
            GL_TEXTURE_2D_ARRAY,
            0,
            rect.x,
            rect.y,
            pageIndex,
            rect.width,
            rect.height,
            1,
            GL_RED,
            GL_UNSIGNED_BYTE,
            bitmap.pixels.data() // padded
        );

        float u0 = float(rect.x) / kAtlasWidth;
        float v0 = float(rect.y) / kAtlasHeight;

        float u1 = float(rect.x + rect.width) / kAtlasWidth;
        float v1 = float(rect.y + rect.height) / kAtlasHeight;

        entries_[key] = GlyphAtlasEntry{
            pageIndex,
            {u0, v0}, {u1, v1},
            bitmap.bitmapLeft, bitmap.bitmapTop,
            bitmap.width, bitmap.height
        };
        ++generation_;
    }

    return true;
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

    const int w = width + kPadding;
    const int h = height + kPadding;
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

    AtlasRect rect{ next.cursorX, next.cursorY, width, height };

    next.cursorX += w;
    next.rowHeight = std::max(next.rowHeight, h);

    page = next;
    return rect;
}

bool GlyphAtlas::debugDumpPageToPGM(std::uint32_t pageIndex, const std::string& path) const {
    if (texture_ == 0 || pageIndex >= kPageCount) {
        return false;
    }

    // glGetTexImage reads from the currently bound texture; save/restore the
    // caller's binding so we don't disturb whatever was bound.
    GLint prevBinding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prevBinding);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_);

    GLint prevPackAlignment = 0;
    glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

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

    glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(prevBinding));
    glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlignment);

    if (err != GL_NO_ERROR) {
        return false;
    }

    const std::uint8_t* pageData = all.data() + std::size_t(pageIndex) * layerSize;

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    // Binary PGM (P5): magic, width, height, maxval, then raw bytes.
    out << "P5\n" << kAtlasWidth << ' ' << kAtlasHeight << "\n255\n";

    // Flip rows so the image reads naturally. PGM displays its first row at
    // the top, while OpenGL's first row is at V=0 (bottom). Writing from
    // kAtlasHeight-1 down to 0 puts V=0 at the bottom of the image, which
    // matches what the renderer samples when a quad is drawn with V increasing
    // upward. If glyphs appear upside down here, they'll appear upside down
    // on screen too — which is exactly the V-flip bug we want to catch.
    for (int y = kAtlasHeight - 1; y >= 0; --y) {
        out.write(
            reinterpret_cast<const char*>(pageData + std::size_t(y) * kAtlasWidth),
            kAtlasWidth
        );
    }

    return static_cast<bool>(out);
}

}  // namespace render

