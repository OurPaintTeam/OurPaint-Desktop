#include "TextSystem.h"

#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <stdexcept>

#include "DefaultFont.h"

#include <ft2build.h>
#include FT_FREETYPE_H

using namespace render;

namespace {}  // namespace

namespace render::text {

struct TextSystem::Impl {
private:
    struct GlyphKey {
        GlyphId id;
        std::uint32_t height;
        bool operator==(const GlyphKey&) const = default;
    };
    struct GlyphKeyHash {
        size_t operator()(const GlyphKey& k) const {
            return std::hash<uint64_t>{}((uint64_t(k.id) << 32) | k.height);
        }
    };

public:
    Impl() {
        if (FT_Init_FreeType(&library_)) {
            throw std::runtime_error("Failed to initialize FreeType");
        }
    }

    ~Impl() {
        if (library_) {
            FT_Done_FreeType(library_);
        }
    }

    bool loadFont(std::span<const std::byte> fontData) {
        fontBuffer_.assign(fontData.begin(), fontData.end());

        FT_Face tmpFace = nullptr;
        FT_Error err = FT_New_Memory_Face(
            library_,
            reinterpret_cast<const FT_Byte*>(fontBuffer_.data()),
            static_cast<FT_Long>(fontBuffer_.size()),
            0,
            &tmpFace
        );

        if (err != 0) {
            fontBuffer_.clear();
            return false;
        }

        if (face_) {
            FT_Done_Face(face_);
        }
        face_ = tmpFace;
        glyphCache_.clear();

        return true;
    }

    std::optional<TextMetrics> measureText(std::string_view text, double heightPx) const {
        const auto run = layout(text, heightPx);
        if (!run) {
            return std::nullopt;
        }

        return run->metrics;
    }

    std::optional<GlyphRun> layout(std::string_view text, double heightPx) const {
        if (!face_ || !std::isfinite(heightPx) || heightPx > 0.) {
            return std::nullopt;
        }

        FT_Error err = FT_Set_Pixel_Sizes(face_, 0, static_cast<FT_UInt>(std::round(heightPx)));
        if (err != 0) {
            return std::nullopt;
        }

        GlyphRun run;
        double penX = 0.0;
        FT_UInt prevGlyph = 0;
        bool useKerning = FT_HAS_KERNING(face_);

        // Simple UTF-8 decoder
        auto nextCodepoint = [](std::string_view s, size_t& i) -> std::optional<FT_ULong> {
            if (i >= s.size()) {
                return std::nullopt;
            }
            unsigned char b0 = static_cast<unsigned char>(s[i]);

            // hex     dec    bin
            // 0x80    128    1000 0000
            // 0xE0    224    1110 0000
            // 0xC0    192    1100 0000

            if (b0 < 0x80) { // 1 byte
                ++i;
                return b0;
            }
            if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
                unsigned char b1 = static_cast<unsigned char>(s[i+1]);
                FT_ULong cp = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
                i += 2;
                return cp;
            }
            if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
                unsigned char b1 = static_cast<unsigned char>(s[i+1]);
                unsigned char b2 = static_cast<unsigned char>(s[i+2]);
                FT_ULong cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
                i += 3;
                return cp;
            }
            if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
                unsigned char b1 = static_cast<unsigned char>(s[i+1]);
                unsigned char b2 = static_cast<unsigned char>(s[i+2]);
                unsigned char b3 = static_cast<unsigned char>(s[i+3]);
                FT_ULong cp = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
                i += 4;
                return cp;
            }
            ++i;
            return 0;
        };

        size_t i = 0;
        while (auto cp = nextCodepoint(text, i)) {
            FT_UInt glyphIndex = FT_Get_Char_Index(face_, *cp);
            if (glyphIndex == 0) {
                continue;
            }

            if (useKerning && prevGlyph) {
                FT_Vector kerning{};
                if (FT_Get_Kerning(face_, prevGlyph, glyphIndex, FT_KERNING_DEFAULT, &kerning) == 0) {
                    penX += static_cast<double>(kerning.x) / 64.0;
                }
            }

            if (FT_Load_Glyph(face_, glyphIndex, FT_LOAD_DEFAULT) != 0) {
                continue;
            }

            GlyphPlacement placement;
            placement.glyphId = glyphIndex;
            placement.positionPx = {penX, 0.0}; // y = 0 (base line)
            run.glyphs.push_back(placement);

            penX += static_cast<double>(face_->glyph->advance.x) / 64.0;
            prevGlyph = glyphIndex;
        }

        run.metrics.width = penX;
        run.metrics.ascent  =  static_cast<double>(face_->size->metrics.ascender) / 64.0;
        run.metrics.descent = -static_cast<double>(face_->size->metrics.descender) / 64.0;
        run.leftPx = 0.0; // for LTR-text left = 0

        return run;
    }

    std::optional<BitmapGlyphData> rasterizeGlyph(GlyphId glyphId, std::uint32_t pixelHeight) {
        if (glyphCache_.contains({glyphId, pixelHeight})) {
            return glyphCache_[{glyphId, pixelHeight}];
        }

        if (!face_ || pixelHeight == 0) {
            return std::nullopt;
        }

        FT_Set_Pixel_Sizes(face_, 0, static_cast<FT_UInt>(pixelHeight));

        // Load glyph and render to bitmap (8-bit grayscale)
        FT_Error err = FT_Load_Glyph(face_, glyphId, FT_LOAD_DEFAULT | FT_LOAD_RENDER);
        if (err != 0) {
            return std::nullopt;
        }

        FT_GlyphSlot slot = face_->glyph;
        const FT_Bitmap& bmp = slot->bitmap;

        BitmapGlyphData out;
        out.width  = bmp.width;
        out.height = bmp.rows;
        out.bitmapLeft = slot->bitmap_left;
        out.bitmapTop  = slot->bitmap_top;

        // Copy pixels using pitch
        out.pixels.resize(static_cast<size_t>(bmp.width) * bmp.rows);
        for (unsigned y = 0; y < bmp.rows; ++y) {
            const uint8_t* srcRow = bmp.buffer + y * bmp.pitch;
            std::copy_n(srcRow, bmp.width, out.pixels.begin() + y * bmp.width);
        }

        glyphCache_[{glyphId, pixelHeight}] = out;

        return out;
    }

private:
    FT_Library library_ = nullptr;
    FT_Face face_ = nullptr;
    std::vector<std::byte> fontBuffer_;

    std::unordered_map<GlyphKey, BitmapGlyphData, GlyphKeyHash> glyphCache_;
};

TextSystem::TextSystem() : impl_(std::make_unique<Impl>()) {
    if (!loadFont(defaultFontData())) {
        throw std::runtime_error("Failed to load embedded default font");
    }
}

TextSystem::~TextSystem() = default;

bool TextSystem::loadFont(std::span<const std::byte> fontData) {
    return impl_->loadFont(fontData);
}

std::optional<TextMetrics> TextSystem::measureText(std::string_view text, double heightPx) const {
    return impl_->measureText(text, heightPx);
}

std::optional<GlyphRun> TextSystem::layout(std::string_view text, double heightPx) const {
    return impl_->layout(text, heightPx);
}

std::optional<BitmapGlyphData> TextSystem::rasterizeGlyph(GlyphId glyphId, std::uint32_t pixelHeight) {
    return impl_->rasterizeGlyph(glyphId, pixelHeight);
}

}

