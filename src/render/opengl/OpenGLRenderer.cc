#include "OpenGLRenderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <initializer_list>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <type_traits>
#include <iostream>
#include <vector>

#include "Base.h"
#include "Shaders.h"

namespace render {
namespace {

constexpr int kPatternResolution = 1024;
constexpr int kPatternCount = static_cast<int>(StipplePattern::LAST) + 1;
using Pattern = std::array<float, kPatternResolution>;

// Each pair is an ink length followed by a gap. A zero-length dash is a round dot.
Pattern makePattern(std::initializer_list<float> lengths) {
    Pattern samples{};
    const float period = std::accumulate(lengths.begin(), lengths.end(), 0.0f);
    float start = 0.0f;
    bool gap = false;
    for (float length : lengths) {
        const float end = start + length;
        if (gap) {
            for (int i = 0; i < kPatternResolution; ++i) {
                const float position = period * i / kPatternResolution;
                if (position > start && position < end) {
                    samples[i] = std::min(position - start, end - position) / period;
                }
            }
        }
        start = end;
        gap = !gap;
    }
    return samples;
}

void uploadPatterns() {
    // Layer order follows StipplePattern. A zero distance everywhere gives a solid line.
    const std::array<Pattern, kPatternCount> patterns = {
        Pattern{},                                  // CONTINUOUS
        makePattern({1, 2}),                        // SHORT_DASH
        makePattern({1, 1}),                        // DASH
        makePattern({2, 0.5f}),                     // LONG_DASH
        makePattern({1, 0.5f, 0, 0.5f}),            // DASH_DOT
        makePattern({1, 0.5f, 0, 0.5f, 0, 0.5f}),   // DASH_DOT_DOT
        makePattern({0, 1}),                        // DOT
        makePattern({1, 2}),                        // FREEHAND fallback
        makePattern({1, 2}),                        // ZIGZAG fallback
    };
    glTexImage2D(GL_TEXTURE_1D_ARRAY, 0, GL_R32F, kPatternResolution, kPatternCount, 0, GL_RED, GL_FLOAT, patterns.data());
    glTexParameteri(GL_TEXTURE_1D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_1D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
}

template <typename Instance>
void uploadInstances(GLuint buffer, const std::vector<Instance>& instances, std::uint64_t revision, std::uint64_t& uploadedRevision) {
    if (instances.empty() || (revision != 0 && revision == uploadedRevision)) {
        return;
    }
    if (instances.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
        instances.size() > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) / sizeof(Instance)) {
        throw std::length_error("Too many billboard instances");
    }
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(Instance)), instances.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    uploadedRevision = revision;
}

void setDepthMode(DepthMode mode) {
    if (mode == DepthMode::Tested) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
    } else {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
    }
}

glm::dvec2 alignmentPivot(const text::GlyphRun& run, const TextStyle& style) {
    double left = run.leftPx;
    double right = left + run.metrics.width;
    double top = -run.metrics.ascent;
    double bottom = run.metrics.descent;

    glm::dvec2 pivot{left, 0.0};

    switch (style.hAlign) {
        case TextHorizontalAlign::Left:
            break;
        case TextHorizontalAlign::Center:
            pivot.x = (left + right) * 0.5;
            break;
        case TextHorizontalAlign::Right:
            pivot.x = right;
            break;
    }

    switch (style.vAlign) {
        case TextVerticalAlign::Top:
            pivot.y = top;
            break;
        case TextVerticalAlign::Middle:
            pivot.y = (top + bottom) * 0.5;
            break;
        case TextVerticalAlign::Baseline:
            break;
        case TextVerticalAlign::Bottom:
            pivot.y = bottom;
            break;
    }

    return pivot;
}

}  // namespace

OpenGLRenderer::OpenGLRenderer(text::TextSystem& textSystem) : textSystem_(textSystem) {}

OpenGLRenderer::~OpenGLRenderer() {
    shutdown();
}

bool OpenGLRenderer::init() {
    if (edgeVAO_ != 0) {
        return true;
    }
    if (!initEdgePipeline()) {
        shutdown();
        return false;
    }
    if (!initPointPipeline()) {
        shutdown();
        return false;
    }
    if (atlas_.init() != AtlasStatus::Success || !initTextPipeline()) {
        shutdown();
        return false;
    }

    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    return true;
}

void OpenGLRenderer::shutdown() {
    uploadedEdgeRevision_ = 0;
    uploadedPointRevision_ = 0;
    edgeShader_.clear();
    if (edgeVAO_) {
        glDeleteVertexArrays(1, &edgeVAO_);
        edgeVAO_ = 0;
    }
    if (edgeVBO_) {
        glDeleteBuffers(1, &edgeVBO_);
        edgeVBO_ = 0;
    }
    if (edgeTexture_) {
        glDeleteTextures(1, &edgeTexture_);
        edgeTexture_ = 0;
    }

    pointShader_.clear();
    if (pointVAO_) {
        glDeleteVertexArrays(1, &pointVAO_);
        pointVAO_ = 0;
    }
    if (pointVBO_) {
        glDeleteBuffers(1, &pointVBO_);
        pointVBO_ = 0;
    }

    textShader_.clear();
    if (textVAO_) {
        glDeleteVertexArrays(1, &textVAO_);
        textVAO_ = 0;
    }
    if (textVBO_) {
        glDeleteBuffers(1, &textVBO_);
        textVBO_ = 0;
    }

    atlas_.shutdown();
}

void OpenGLRenderer::resize(int width, int height) {
    glViewport(0, 0, std::max(width, 1), std::max(height, 1));
}

void OpenGLRenderer::render(const RenderData& data, const Camera& camera) {
    if (!edgeVAO_ || !pointVAO_) {
        return;
    }

    DepthMode depthMode = DepthMode::Tested;
    setDepthMode(depthMode);
    glDepthFunc(GL_LEQUAL);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    uploadInstances(edgeVBO_, data.edgeInstances, data.edgeRevision, uploadedEdgeRevision_);
    uploadInstances(pointVBO_, data.pointInstances, data.pointRevision, uploadedPointRevision_);
    const bool textsReady = prepareTexts(data, camera.viewport().devicePixelRatio);

    const glm::vec2 viewportPx(camera.viewport().logicalWidth, camera.viewport().logicalHeight);
    const glm::mat4 world = camera.viewProjectionMatrix();
    glm::mat4 screen = glm::ortho(0.0f, viewportPx.x, viewportPx.y, 0.0f);
    screen[2][2] = 1.0f;  // Preserve the NDC depth returned by Camera3D::worldToScreen.

    for (const RenderLayer& layer : data.layers) {
        if (layer.depthMode != depthMode) {
            depthMode = layer.depthMode;
            setDepthMode(depthMode);
        }
        const auto& mvp = layer.space == CoordinateSpace::World ? world : screen;
        if (layer.edges.count > 0) {
            renderEdges(layer.edges, mvp, viewportPx);
        }
        if (layer.points.count > 0) {
            renderPoints(layer.points, mvp, viewportPx);
        }

        if (textsReady && layer.texts.count > 0) {
            auto begin = layer.texts.first;
            auto end = begin + layer.texts.count;

            InstanceRange range{firstGlyph_[begin],firstGlyph_[end] - firstGlyph_[begin]};

            if (range.count > 0) {
                glDepthMask(GL_FALSE);
                renderTexts(range, mvp, viewportPx);
                glDepthMask(GL_TRUE);
            }
        }
    }
    if (depthMode != DepthMode::Tested) {
        setDepthMode(DepthMode::Tested);
    }
}

bool OpenGLRenderer::initEdgePipeline() {
    edgeShader_.setVertexShaderSource(shaders::edge_vert);
    edgeShader_.setFragmentShaderSource(shaders::edge_frag);
    if (!edgeShader_.compile()) {
        return false;
    }

    edgeMatrixLoc_ = edgeShader_.uniformLocation("viewProj");
    edgeViewportLoc_ = edgeShader_.uniformLocation("viewportPx");
    patternLoc_ = edgeShader_.uniformLocation("patterns");
    renderPassLoc_ = edgeShader_.uniformLocation("renderPass");
    if (edgeMatrixLoc_ < 0 || edgeViewportLoc_ < 0 || patternLoc_ < 0 || renderPassLoc_ < 0) {
        return false;
    }
    edgeShader_.enable();
    glUniform1i(patternLoc_, 0);
    edgeShader_.disable();

    glGenVertexArrays(1, &edgeVAO_);
    glGenBuffers(1, &edgeVBO_);
    glGenTextures(1, &edgeTexture_);
    if (!edgeVAO_ || !edgeVBO_ || !edgeTexture_) {
        return false;
    }

    glBindVertexArray(edgeVAO_);
    for (GLuint index = 0; index < 5; ++index) {
        glEnableVertexAttribArray(index);
        glVertexAttribDivisor(index, 1);
    }
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_1D_ARRAY, edgeTexture_);
    uploadPatterns();

    glBindTexture(GL_TEXTURE_1D_ARRAY, 0);
    return glGetError() == GL_NO_ERROR;
}

void OpenGLRenderer::renderEdges(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx) {
    edgeShader_.enable();
    glUniformMatrix4fv(edgeMatrixLoc_, 1, GL_FALSE, glm::value_ptr(mvp));
    glUniform2fv(edgeViewportLoc_, 1, glm::value_ptr(viewportPx));

    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, 0);
    glBindTexture(GL_TEXTURE_1D_ARRAY, edgeTexture_);

    // GL 3.3 has no base instance. Offset the instanced attributes, keeping gl_VertexID at zero.
    static_assert(std::is_standard_layout_v<EdgeInstance>);
    static_assert(offsetof(EdgeInstance, featherPx) == offsetof(EdgeInstance, phasePx) + 3 * sizeof(float));
    constexpr GLsizei stride = sizeof(EdgeInstance);
    const auto offset = [base = range.first * sizeof(EdgeInstance)](std::size_t member) {
        return reinterpret_cast<const void*>(base + member);
    };
    glBindVertexArray(edgeVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, edgeVBO_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(EdgeInstance, a)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(EdgeInstance, b)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, offset(offsetof(EdgeInstance, phasePx)));
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, offset(offsetof(EdgeInstance, rgba)));
    glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, stride, offset(offsetof(EdgeInstance, patternLayer)));


    // Opaque pass
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUniform1i(renderPassLoc_, 0);

    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 8, static_cast<GLsizei>(range.count));

    // Antialiasing pass
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glUniform1i(renderPassLoc_, 1);

    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 8, static_cast<GLsizei>(range.count));

    glDepthMask(GL_TRUE);


    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_1D_ARRAY, 0);
    edgeShader_.disable();
}

bool OpenGLRenderer::initPointPipeline() {
    pointShader_.setVertexShaderSource(shaders::point_vert);
    pointShader_.setFragmentShaderSource(shaders::point_frag);
    if (!pointShader_.compile()) {
        return false;
    }

    pointMatrixLoc_ = pointShader_.uniformLocation("viewProj");
    pointViewportLoc_ = pointShader_.uniformLocation("viewportPx");
    if (pointMatrixLoc_ < 0 || pointViewportLoc_ < 0) {
        return false;
    }

    glGenVertexArrays(1, &pointVAO_);
    glGenBuffers(1, &pointVBO_);
    if (!pointVAO_ || !pointVBO_) {
        return false;
    }

    glBindVertexArray(pointVAO_);
    for (GLuint index = 0; index < 3; ++index) {
        glEnableVertexAttribArray(index);
        glVertexAttribDivisor(index, 1);
    }
    glBindVertexArray(0);

    return glGetError() == GL_NO_ERROR;
}

void OpenGLRenderer::renderPoints(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx) {
    pointShader_.enable();
    glUniformMatrix4fv(pointMatrixLoc_, 1, GL_FALSE, glm::value_ptr(mvp));
    glUniform2fv(pointViewportLoc_, 1, glm::value_ptr(viewportPx));

    static_assert(std::is_standard_layout_v<PointInstance>);
    static_assert(offsetof(PointInstance, featherPx) == offsetof(PointInstance, radiusPx) + sizeof(float));
    constexpr GLsizei stride = sizeof(PointInstance);
    const auto offset = [base = range.first * sizeof(PointInstance)](std::size_t member) {
        return reinterpret_cast<const void*>(base + member);
    };
    glBindVertexArray(pointVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, pointVBO_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(PointInstance, position)));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, offset(offsetof(PointInstance, radiusPx)));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, offset(offsetof(PointInstance, rgba)));
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(range.count));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    pointShader_.disable();
}

bool OpenGLRenderer::initTextPipeline() {
    textShader_.setVertexShaderSource(shaders::text_vert);
    textShader_.setFragmentShaderSource(shaders::text_frag);
    if (!textShader_.compile()) {
        return false;
    }

    textMatrixLoc_ = textShader_.uniformLocation("viewProj");
    textViewportLoc_ = textShader_.uniformLocation("viewportPx");
    textAtlasLoc_ = textShader_.uniformLocation("glyphAtlas");
    if (textMatrixLoc_ < 0 || textViewportLoc_ < 0 || textAtlasLoc_ < 0) {
        return false;
    }

    glGenVertexArrays(1, &textVAO_);
    glGenBuffers(1, &textVBO_);
    if (!textVAO_ || !textVBO_) {
        return false;
    }

    glBindVertexArray(textVAO_);
    for (GLuint index = 0; index < 6; ++index) {
        glEnableVertexAttribArray(index);
        glVertexAttribDivisor(index, 1);
    }
    glBindVertexArray(0);

    return glGetError() == GL_NO_ERROR;
}

bool OpenGLRenderer::prepareTexts(const RenderData& data,double devicePixelRatio) {
    const auto fontRevision = textSystem_.fontRevision();

    if (atlasFontRevision_ != fontRevision) {
        atlas_.clear();
        atlasFontRevision_ = fontRevision;
    }

    std::cout << devicePixelRatio << '\n';

    const TextCacheKey key{
        data.textRevision,
        fontRevision,
        atlas_.generation(),
        devicePixelRatio
    };

    if (data.textRevision != 0 && preparedTextKey_ == key) {
        return true;
    }

    preparedTextKey_.reset();

    if (!rebuildTexts(data, devicePixelRatio)) {
        return false;
    }

    if (data.textRevision != 0) {
        preparedTextKey_ = TextCacheKey{
            data.textRevision,
            fontRevision,
            atlas_.generation(),
            devicePixelRatio
        };
    }

    return true;
}

bool OpenGLRenderer::rebuildTexts(const RenderData& data, double devicePixelRatio) {
    struct PreparedText {
        text::GlyphRun run;
        std::uint32_t ppem = 0;
    };


    // First - layout
    std::vector<PreparedText> runs(data.texts.size());
    std::vector<GlyphKey> keys;

    for (std::size_t i = 0; i < data.texts.size(); ++i) {
        const Text& label = data.texts[i];

        const double h = label.style.heightPx;
        const double rounded = std::round(h * devicePixelRatio);

        if (!std::isfinite(rounded) || rounded > UINT16_MAX) {
            continue;
        }

        auto run = textSystem_.layout(label.utf8Text, h);
        if (!run) {
            continue;
        }

        const auto ppem = static_cast<std::uint32_t>(std::max(1.0, rounded));

        for (const auto& glyph : run->glyphs) {
            keys.push_back({glyph.glyphId, ppem});
        }

        runs[i] = {std::move(*run), ppem};
    }


    // Second - atlas preparing
    const auto status = atlas_.prepare(keys, textSystem_);
    if (status != AtlasStatus::Success) {
        return false;
    }


    // Third - make glyph instances
    glyphInstances_.clear();
    firstGlyph_.clear();

    firstGlyph_.push_back(0);

    for (std::size_t i = 0; i < data.texts.size(); ++i) {
        const auto& [run, ppem] = runs[i];
        const Text& label = data.texts[i];

        if (ppem == 0) {
            firstGlyph_.push_back(glyphInstances_.size());
            continue;
        }

        const glm::dvec2 pivot = alignmentPivot(run, label.style);
        const double k = label.style.heightPx / ppem;

        double rotCos = std::cos(label.rotationRad);
        double rotSin = std::sin(label.rotationRad);
        for (const auto& glyph : run.glyphs) {
            const auto* entry = atlas_.find({glyph.glyphId, ppem});

            if (!entry) {
                return false;
            }

            if (entry->width == 0 || entry->height == 0) {
                continue;
            }

            GlyphInstance instance{};

            instance.anchor[0] = label.anchor.x;
            instance.anchor[1] = label.anchor.y;
            instance.anchor[2] = label.anchor.z;

            const glm::dvec2 bearing{ entry->bitmapLeft, -entry->bitmapTop };
            const glm::dvec2 maskMin = glyph.positionPx + bearing * k;
            const glm::dvec2 rectMin = maskMin - pivot;
            instance.rectMinPx[0] = static_cast<float>(rectMin.x);
            instance.rectMinPx[1] = static_cast<float>(rectMin.y);
            instance.rectSizePx[0] = static_cast<float>(entry->width * k);
            instance.rectSizePx[1] = static_cast<float>(entry->height * k);

            instance.offsetPx[0] = label.offsetPx.x;
            instance.offsetPx[1] = label.offsetPx.y;
            instance.rotation[0] = rotCos;
            instance.rotation[1] = rotSin;
            instance.uvMin[0] = entry->uvMin.x;
            instance.uvMin[1] = entry->uvMin.y;
            instance.uvMax[0] = entry->uvMax.x;
            instance.uvMax[1] = entry->uvMax.y;
            instance.page = entry->page;
            instance.rgba[0] = toByte(label.style.color.r);
            instance.rgba[1] = toByte(label.style.color.g);
            instance.rgba[2] = toByte(label.style.color.b);
            instance.rgba[3] = toByte(label.style.color.a);

            glyphInstances_.push_back(instance);
        }

        firstGlyph_.push_back(glyphInstances_.size());
    }


    // Fourth - upload to buffers
    uploadInstances(textVBO_, glyphInstances_, 0, uploadedTextRevision_);

    // static bool b = true;
    // if (b) {
    //     atlas_.debugDumpPageToPGM(0, "atlas_0__.pgm");
    //     atlas_.debugDumpPageToPGM(1, "atlas_1__.pgm");
    //     b = false;
    // }

    return true;
}

void OpenGLRenderer::renderTexts(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx) {
    textShader_.enable();
    glUniformMatrix4fv(textMatrixLoc_, 1, GL_FALSE, glm::value_ptr(mvp));
    glUniform2fv(textViewportLoc_, 1, glm::value_ptr(viewportPx));

    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, 0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, atlas_.texture());

    glUniform1i(textAtlasLoc_, 0);

    constexpr GLsizei stride = sizeof(GlyphInstance);
    const auto offset = [base = range.first * sizeof(GlyphInstance)](std::size_t member) {
        return reinterpret_cast<const void*>(base + member);
    };
    glBindVertexArray(textVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, textVBO_);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, offset(offsetof(GlyphInstance, anchor)));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, offset(offsetof(GlyphInstance, rectMinPx)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, offset(offsetof(GlyphInstance, offsetPx)));
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, offset(offsetof(GlyphInstance, uvMin)));
    glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, stride, offset(offsetof(GlyphInstance, page)));
    glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, offset(offsetof(GlyphInstance, rgba)));
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(range.count));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    textShader_.disable();
}

}  // namespace render
