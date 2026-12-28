#include "TextSystem.h"

#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <stdexcept>
#include <unordered_map>

#include "DefaultFont.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_BBOX_H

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

    static constexpr FT_ULong kReplacement = '?';

    std::vector<FT_ULong> utf8ToCodepoints(std::string_view str) const {
        std::vector<FT_ULong> result;
        result.reserve(str.size()); // upper bound: 1 codepoint per byte (ASCII case)

        // UTF-8 bit patterns:
        //   1 byte:  0xxxxxxx                    — ASCII, values < 0x80
        //   2 bytes: 110xxxxx 10xxxxxx           — mask 0xE0, pattern 0xC0
        //   3 bytes: 1110xxxx 10xxxxxx 10xxxxxx  — mask 0xF0, pattern 0xE0
        //   4 bytes: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx — mask 0xF8, pattern 0xF0
        //
        // Leading byte carries 7 / 5 / 4 / 3 data bits (masks 0x7F / 0x1F / 0x0F / 0x07);
        // every continuation byte carries 6 data bits (mask 0x3F).

        // 0x80 = 1000_0000
        // 0xE0 = 1110_0000
        // 0xC0 = 1100_0000
        // 0xF0 = 1111_0000
        // 0xE0 = 1110_0000
        // 0xF8 = 1111_1000
        // 0xF0 = 1111_0000
        // 0x1F = 0001_1111
        // 0x0F = 0000_1111
        // 0x07 = 0000_0111
        // 0x3F = 0011_1111

        static constexpr FT_ULong minForLen[] = {0, 0, 0x80, 0x800, 0x10000};

        size_t i = 0;
        while (i < str.size()) {
            uint8_t c = static_cast<uint8_t>(str[i]);
            FT_ULong cp = 0;
            size_t bytes = 0;

            if ((c & 0x80) == 0) {
                // 1-byte sequence (ASCII)
                cp = c;
                bytes = 1;
            } else if ((c & 0xE0) == 0xC0) {
                // 2-byte sequence: 110xxxxx
                cp = c & 0x1F;
                bytes = 2;
            } else if ((c & 0xF0) == 0xE0) {
                // 3-byte sequence: 1110xxxx
                cp = c & 0x0F;
                bytes = 3;
            } else if ((c & 0xF8) == 0xF0) {
                // 4-byte sequence: 11110xxx
                cp = c & 0x07;
                bytes = 4;
            } else {
                // Invalid leading byte: skip it and try to resync.
                result.push_back(kReplacement);
                i++;
                continue;
            }

            // Reject a truncated sequence at the end of the string.
            if (i + bytes > str.size()) {
                result.push_back(kReplacement);
                break;
            }

            // Append the 6 data bits from each continuation byte.
            bool valid = true;
            for (size_t j = 1; j < bytes; ++j) {
                uint8_t byte = static_cast<uint8_t>(str[i + j]);
                if ((byte & 0xC0) != 0x80) {
                    valid = false;
                    break;
                }
                cp = (cp << 6) | (byte & 0x3F);
            }
            if (!valid) {
                result.push_back(kReplacement);
                ++i;
                continue;
            }

            // Overlong encoding.
            if (cp < minForLen[bytes]) {
                result.push_back(kReplacement);
                ++i;
                continue;
            }
            // UTF-16 surrogates are not allowed in UTF-8.
            if (bytes == 3 && cp >= 0xD800 && cp <= 0xDFFF) {
                result.push_back(kReplacement);
                ++i;
                continue;
            }
            // Beyond Unicode range.
            if (cp > 0x10FFFF) {
                result.push_back(kReplacement);
                ++i;
                continue;
            }

            result.push_back(cp);
            i += bytes;
        }
        return result;
    }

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
        // Check font data
        std::vector<std::byte> newBuffer(fontData.begin(), fontData.end());
        FT_Face newFace = nullptr;
        FT_Error err = FT_New_Memory_Face(
            library_,
            reinterpret_cast<const FT_Byte*>(newBuffer.data()),
            static_cast<FT_Long>(newBuffer.size()),
            0,
            &newFace
        );
        if (err != 0) {
            return false;
        }

        // Reject fonts we cannot render: bitmap-only (no outlines) or with
        // missing/degenerate metrics (units_per_EM == 0 would break scaling).
        if (!FT_IS_SCALABLE(newFace) || newFace->units_per_EM == 0) {
            FT_Done_Face(newFace);
            return false;
        }

        // Commit
        if (face_) {
            FT_Done_Face(face_);
        }
        face_ = newFace;
        fontBuffer_ = std::move(newBuffer);

        ++fontRevision_;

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
        if (!face_ || !FT_IS_SCALABLE(face_) || face_->units_per_EM == 0 ||
            !std::isfinite(heightPx) || heightPx <= 0. || heightPx > 1e6) {
            return std::nullopt;
        }

        GlyphRun run;
        double penX = 0.0;
        FT_UInt prevGlyph = 0;
        bool hasKerning = FT_HAS_KERNING(face_);
        double scale = heightPx / face_->units_per_EM;

        std::vector<FT_ULong> utf8Text = utf8ToCodepoints(text);
        run.glyphs.reserve(utf8Text.size());

        double left     = 0.;
        double right    = 0.;
        double ascent   = 0.;
        double descent  = 0.;

        for (FT_ULong code : utf8Text) {
            FT_UInt glyphIndex = FT_Get_Char_Index(face_, code);
            if (glyphIndex == 0) {
                glyphIndex = FT_Get_Char_Index(face_, '?');

                if (glyphIndex == 0) {
                    return std::nullopt;
                }
            }

            if (FT_Load_Glyph(face_, glyphIndex, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) != 0) {
                return std::nullopt;
            }

            if (hasKerning && prevGlyph) {
                FT_Vector kerning{};
                if (FT_Get_Kerning(face_, prevGlyph, glyphIndex, FT_KERNING_UNSCALED, &kerning) == 0) {
                    penX += static_cast<double>(kerning.x) * scale;
                }
            }

            double advancePx = face_->glyph->metrics.horiAdvance * scale;

            GlyphPlacement placement;
            placement.glyphId = glyphIndex;
            placement.positionPx = {penX, 0.0}; // y = 0 (baseline)
            run.glyphs.push_back(placement);


            FT_GlyphSlot slot = face_->glyph;
            if (slot->format == FT_GLYPH_FORMAT_OUTLINE && slot->outline.n_points > 0) {
                FT_BBox box{};

                if (FT_Outline_Get_BBox(&slot->outline, &box) != 0) {
                    return std::nullopt;
                }

                left = std::min(left, penX + box.xMin * scale);
                right = std::max(right, penX + box.xMax * scale);

                ascent = std::max(ascent, box.yMax * scale);
                descent = std::max(descent, -box.yMin * scale);
            }


            penX += advancePx;
            prevGlyph = glyphIndex;
        }

        right = std::max(right, penX);

        run.leftPx = left;
        run.metrics.width = right - left;
        run.metrics.ascent = ascent;
        run.metrics.descent = descent;

        return run;
    }

    std::optional<BitmapGlyphData> rasterizeGlyph(GlyphId glyphId, std::uint32_t pixelHeight) {
        if (!face_ || pixelHeight == 0 || pixelHeight > UINT16_MAX) {
            return std::nullopt;
        }

        if (FT_Set_Pixel_Sizes(face_, 0, pixelHeight) != 0) {
            return std::nullopt;
        }

        // Load glyph and render to bitmap (8-bit grayscale)
        FT_Error err = FT_Load_Glyph(
            face_,
            glyphId,
            FT_LOAD_NO_HINTING |
            FT_LOAD_NO_BITMAP |
            FT_LOAD_RENDER
        );
        if (err != 0) {
            return std::nullopt;
        }

        FT_GlyphSlot slot = face_->glyph;
        const FT_Bitmap& bmp = slot->bitmap;


        BitmapGlyphData out;

        out.width = bmp.width;
        out.height = bmp.rows;
        out.bitmapLeft = slot->bitmap_left;
        out.bitmapTop = slot->bitmap_top;

        if (bmp.width == 0 || bmp.rows == 0) {
            return out;
        }

        if (!bmp.buffer || bmp.pixel_mode != FT_PIXEL_MODE_GRAY || bmp.num_grays != 256) {
            return std::nullopt;
        }

        const size_t width = bmp.width;
        const size_t rows = bmp.rows;
        const size_t stride = static_cast<size_t>(
            std::abs(static_cast<std::int64_t>(bmp.pitch))
        );

        if (stride < width) {
            return std::nullopt;
        }

        if (width > SIZE_MAX / rows) {
            return std::nullopt;
        }

        out.pixels.resize(width * rows);

        for (size_t y = 0; y < rows; ++y) {
            const size_t srcY = bmp.pitch >= 0 ? y : rows - 1 - y;

            const auto* src = bmp.buffer + srcY * stride;
            auto* dst = out.pixels.data() + y * width;

            std::copy_n(src, width, dst);
        }

        return out;
    }

    std::uint64_t fontRevision() const {
        return fontRevision_;
    }

private:
    FT_Library library_ = nullptr;
    std::vector<std::byte> fontBuffer_;
    FT_Face face_ = nullptr;
    std::uint64_t fontRevision_ = 0;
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

std::uint64_t TextSystem::fontRevision() const {
    return impl_->fontRevision();
}

}

