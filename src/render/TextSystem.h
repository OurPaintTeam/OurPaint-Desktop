#ifndef OURPAINT_RENDER_TEXT_H_
#define OURPAINT_RENDER_TEXT_H_


#include <cstdint>
#include <optional>
#include <vector>
#include <string_view>
#include <span>
#include <memory>

#include "Base.h"

namespace render::text {

using GlyphId = std::uint32_t;

struct TextMetrics {
    double width   = 0.0;
    double ascent  = 0.0;
    double descent = 0.0;
};

struct GlyphPlacement {
    GlyphId glyphId = 0;
    glm::dvec2 positionPx{};
};

struct GlyphRun {
    std::vector<GlyphPlacement> glyphs;
    TextMetrics metrics;
    double leftPx = 0.0;
};

struct BitmapGlyphData {
    std::uint32_t width  = 0;
    std::uint32_t height = 0;

    std::vector<std::uint8_t> pixels;

    int bitmapLeft = 0;
    int bitmapTop  = 0;
};

// CPU-only query using the same font metrics as drawing. Sizes are in pixels;
// callers choose logical or framebuffer pixels through heightPx.
class TextMeasurer {
public:
    virtual ~TextMeasurer() = default;
    virtual std::optional<TextMetrics> measureText(std::string_view text, double heightPx) const = 0;
};

class TextSystem final : public TextMeasurer {
public:
    TextSystem();
    ~TextSystem() override;

    TextSystem(const TextSystem&) = delete;
    TextSystem& operator=(const TextSystem&) = delete;

    bool loadFont(std::span<const std::byte> fontData);

    std::optional<TextMetrics> measureText(std::string_view text, double heightPx) const override;

    std::optional<GlyphRun> layout(std::string_view text, double heightPx) const;

    std::optional<BitmapGlyphData> rasterizeGlyph(GlyphId glyphId, std::uint32_t pixelHeight);

    std::uint64_t fontRevision() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}


#endif // ! OURPAINT_RENDER_TEXT_H_