#include "SnapFeedbackBuilder.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "Camera3D.h"
#include "RenderScene.h"
#include "SnapFeedback.h"
#include "SnapFeedbackStyle.h"

namespace app {
namespace {

bool clipAxis(double origin, double direction, double minimum, double maximum, double& first, double& last) {
    if (direction == 0.0) {
        return origin >= minimum && origin <= maximum;
    }
    double enter = (minimum - origin) / direction;
    double leave = (maximum - origin) / direction;
    if (enter > leave) {
        std::swap(enter, leave);
    }
    first = std::max(first, enter);
    last = std::min(last, leave);
    return first <= last;
}

void appendGuide(const SnapGuide& guide, const render::Camera3D& camera, const render::StrokeStyle& style, render::RenderScene& scene, render::LayerId screen) {
    const auto a = camera.worldToScreen({guide.line.start.x, guide.line.start.y, 0});
    const auto b = camera.worldToScreen({guide.line.end.x, guide.line.end.y, 0});
    if (!a || !b || a->screen == b->screen) {
        return;
    }
    const glm::dvec2 origin = a->screen;
    const auto direction = glm::dvec2(b->screen) - origin;
    const bool infinite = guide.extent == SnapGuideExtent::InfiniteLine;
    double first = infinite ? -std::numeric_limits<double>::infinity() : 0.0;
    double last = infinite ? std::numeric_limits<double>::infinity() : 1.0;
    const auto& viewport = camera.viewport();
    if (clipAxis(origin.x, direction.x, 0, viewport.logicalWidth, first, last) && clipAxis(origin.y, direction.y, 0, viewport.logicalHeight, first, last)) {
        scene.addEdge(screen, {glm::vec3(origin + first * direction, 0), glm::vec3(origin + last * direction, 0), style});
    }
}

}  // namespace

void appendSnapFeedback(const SnapFeedback& feedback, const render::Camera3D& camera, const SnapFeedbackStyle& style, render::RenderScene& scene,
                        render::LayerId screen) {
    for (const auto& guide : feedback.guides) {
        appendGuide(guide, camera, style.guide, scene, screen);
    }
    const auto center = camera.worldToScreen({feedback.position.x, feedback.position.y, 0});
    const auto halfSize = static_cast<float>(style.glyphSizePx * 0.5);
    if (!center || !std::isfinite(halfSize) || halfSize <= 0) {
        return;
    }
    const auto stroke = [&](double x1, double y1, double x2, double y2) {
        const auto start = center->screen + halfSize * glm::vec2(x1, -y1);
        const auto end = center->screen + halfSize * glm::vec2(x2, -y2);
        scene.addEdge(screen, {glm::vec3(start, 0), glm::vec3(end, 0), style.marker});
    };
    switch (feedback.glyph) {
        case SnapGlyph::Point:
            stroke(-1, 0, 1, 0);
            stroke(0, -1, 0, 1);
            break;
        case SnapGlyph::Endpoint:
            stroke(-1, -1, 1, -1);
            stroke(1, -1, 1, 1);
            stroke(1, 1, -1, 1);
            stroke(-1, 1, -1, -1);
            break;
        case SnapGlyph::Midpoint:
            stroke(-1, -1, 1, -1);
            stroke(1, -1, 0, 1);
            stroke(0, 1, -1, -1);
            break;
        case SnapGlyph::Center:
            for (int i = 0; i < 16; ++i) {
                const double start = 2.0 * std::numbers::pi * i / 16.0;
                const double end = 2.0 * std::numbers::pi * (i + 1) / 16.0;
                stroke(std::cos(start), std::sin(start), std::cos(end), std::sin(end));
            }
            break;
        case SnapGlyph::Intersection:
            stroke(-1, -1, 1, 1);
            stroke(-1, 1, 1, -1);
            break;
        case SnapGlyph::Direction:
            stroke(-1, 0, 0, 1);
            stroke(0, 1, 1, 0);
            stroke(1, 0, 0, -1);
            stroke(0, -1, -1, 0);
            break;
        default:
            return;
    }
}

}  // namespace app
