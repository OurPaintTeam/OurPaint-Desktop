#ifndef OURPAINT_RENDER_GLYPH_ATLAS_H_
#define OURPAINT_RENDER_GLYPH_ATLAS_H_

#include <unordered_map>

#include "../TextSystem.h"
#include "glad/gl.h"

namespace render {

static constexpr unsigned int kAtlasWidth = 1024;
static constexpr unsigned int kAtlasHeight = 1024;
static constexpr unsigned int kPageCount = 16;
static constexpr unsigned int kPadding = 1;

// shelf packing

struct AtlasPage {
    int cursorX = 0;
    int cursorY = 0;
    int rowHeight = 0;
};

struct AtlasRect {
    int x;
    int y;
    int width;
    int height;
};

struct GlyphKey {
    text::GlyphId glyphId;
    std::uint32_t pixelHeight;

    bool operator==(const GlyphKey&) const = default;
};

struct GlyphAtlasEntry {
    std::uint32_t page;

    glm::vec2 uvMin;
    glm::vec2 uvMax;

    int bitmapLeft;
    int bitmapTop;

    std::uint32_t width;
    std::uint32_t height;
};

struct GlyphKeyHash {
    std::size_t operator()(const GlyphKey& key) const noexcept {
        std::uint64_t combined = (static_cast<std::uint64_t>(key.glyphId) << 32) | key.pixelHeight;
        return std::hash<std::uint64_t>{}(combined);
    }
};

enum class AtlasStatus {
    Success,
    NotInitialized,
    RasterizationFailed,
    GlyphTooLarge,
    NoSpace,
    UploadFailed
};

class GlyphAtlas {
public:
    GlyphAtlas() = default;
    GlyphAtlas(const GlyphAtlas&) = delete;
    GlyphAtlas operator=(const GlyphAtlas&) = delete;
    GlyphAtlas(GlyphAtlas&&) = delete;
    GlyphAtlas operator=(GlyphAtlas&&) = delete;

    AtlasStatus init();
    void shutdown();

    void clear();

    AtlasStatus prepare(std::span<const GlyphKey> keys, text::TextSystem& textSystem);

    const GlyphAtlasEntry* find(GlyphKey key) const;

    GLuint texture() const;
    std::uint64_t generation() const;

    // Debug: read back the requested atlas page from the GPU and save it as a binary
    bool debugDumpPageToPGM(std::uint32_t pageIndex, const std::string& path) const;

private:
    AtlasStatus tryPrepare(std::span<const GlyphKey> keys, text::TextSystem& textSystem);
    std::optional<AtlasRect> allocateRect(AtlasPage& page, int width, int height);

    GLuint texture_ = 0;

    std::array<AtlasPage, kPageCount> pages_;

    std::unordered_map<GlyphKey, GlyphAtlasEntry, GlyphKeyHash> entries_;

    std::uint64_t generation_ = 0;
};
}

#endif // ! OURPAINT_RENDER_GLYPH_ATLAS_H_