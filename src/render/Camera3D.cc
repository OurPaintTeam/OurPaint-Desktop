#include "Camera3D.h"

#include <algorithm>
#include <array>
#include <glm/gtc/matrix_transform.hpp>

namespace render {
namespace {

bool isFinite(glm::vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

void Camera3D::setViewport(int width, int height, double devicePixelRatio) {
    viewport_.logicalWidth = std::max(1, width);
    viewport_.logicalHeight = std::max(1, height);
    viewport_.devicePixelRatio = std::isfinite(devicePixelRatio) && devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
}

glm::vec3 Camera3D::position() const {
    return target_ - forward() * distance_;
}

glm::vec3 Camera3D::target() const {
    return target_;
}

float Camera3D::distance() const {
    return distance_;
}

float Camera3D::aspectRatio() const {
    return static_cast<float>(viewport_.logicalWidth) / viewport_.logicalHeight;
}

float Camera3D::worldUnitsPerPixel() const {
    const float halfHeight = distance_ * std::tan(glm::radians(fov_) * 0.5f);
    return 2.0f * halfHeight / viewport_.logicalHeight;
}

void Camera3D::orbit(float deltaYaw, float deltaPitch) {
    if (!std::isfinite(deltaYaw) || !std::isfinite(deltaPitch)) {
        return;
    }
    const glm::quat yawRotation = glm::angleAxis(glm::radians(deltaYaw), glm::vec3(0, 0, 1));
    const glm::quat pitchRotation = glm::angleAxis(glm::radians(deltaPitch), glm::vec3(1, 0, 0));
    orientation_ = glm::normalize(yawRotation * orientation_ * pitchRotation);
}

void Camera3D::pan(float dx, float dy) {
    setTarget(target_ + (-dx * right() + dy * up()) * worldUnitsPerPixel());
}

void Camera3D::zoom(float factor) {
    if (!std::isfinite(factor) || factor <= 0.0f) {
        return;
    }

    distance_ = std::clamp(distance_ * factor, minDistance_, maxDistance_);
}

void Camera3D::zoomToCursor(float factor, glm::vec2 cursor) {
    if (!std::isfinite(cursor.x) || !std::isfinite(cursor.y)) {
        return;
    }
    const glm::vec2 center{viewport_.logicalWidth * 0.5f, viewport_.logicalHeight * 0.5f};
    const glm::vec2 offset = cursor - center;
    const float oldScale = worldUnitsPerPixel();
    zoom(factor);
    setTarget(target_ + (offset.x * right() - offset.y * up()) * (oldScale - worldUnitsPerPixel()));
}

void Camera3D::setStandardView(StandardView view) {
    // Camera offsets from the target in a Z-up world, in StandardView order.
    constexpr glm::vec3 front{0, -1, 0};
    constexpr glm::vec3 top{0, 0, 1};
    constexpr glm::vec3 rightSide{1, 0, 0};
    constexpr glm::vec3 back = -front;
    constexpr glm::vec3 bottom = -top;
    constexpr glm::vec3 leftSide = -rightSide;

    static constexpr std::array offsets{
        front, back, top, bottom, rightSide, leftSide,
        front + top, front + bottom, front + rightSide, front + leftSide,
        back + top, back + bottom, back + rightSide, back + leftSide,
        top + rightSide, top + leftSide, bottom + rightSide, bottom + leftSide,
        front + top + rightSide, front + top + leftSide, front + bottom + rightSide, front + bottom + leftSide,
        back + top + rightSide, back + top + leftSide, back + bottom + rightSide, back + bottom + leftSide
    };
    static_assert(offsets.size() == static_cast<std::size_t>(StandardView::BackBottomLeft) + 1);

    const auto index = static_cast<std::size_t>(view);
    if (index >= offsets.size()) {
        return;
    }

    glm::vec3 upHint = top;
    if (view == StandardView::Top || view == StandardView::Bottom) {
        upHint = view == StandardView::Top ? back : front;
    }
    alignToPlane(target_, offsets[index], upHint);
}

void Camera3D::alignToPlane(glm::vec3 center, glm::vec3 normal, glm::vec3 upHint) {
    constexpr float epsilon = 1e-6f;

    if (!isFinite(center) || !isFinite(normal) || !isFinite(upHint) || glm::length(normal) < epsilon || glm::length(upHint) < epsilon) {
        return;
    }

    const glm::vec3 n = glm::normalize(normal);
    glm::vec3 r = glm::cross(glm::normalize(upHint), n);

    if (glm::length(r) < epsilon) {
        return;
    }

    r = glm::normalize(r);
    const glm::vec3 u = glm::cross(n, r);
    const glm::mat3 basis(r, u, n);

    orientation_ = glm::normalize(glm::quat_cast(basis));
    target_ = center;
}

void Camera3D::fitAll(const AABB& bounds, float padding) {
    if (!bounds.isValid() || !std::isfinite(padding)) {
        return;
    }

    padding = std::max(padding, 1.0f);

    const glm::vec3 center = bounds.center();
    const glm::vec3 extents = bounds.extents();

    const glm::vec3 r = right();
    const glm::vec3 u = up();
    const glm::vec3 f = forward();

    const float tanY = std::tan(glm::radians(fov_) * 0.5f);
    const float tanX = tanY * aspectRatio();

    float requiredDistance = minDistance_;
    float halfDepth = 0.0f;

    for (int i = 0; i < 8; ++i) {
        const glm::vec3 v{
            (i & 1) ? extents.x : -extents.x,
            (i & 2) ? extents.y : -extents.y,
            (i & 4) ? extents.z : -extents.z
        };

        const float x = glm::dot(v, r);
        const float y = glm::dot(v, u);
        const float z = glm::dot(v, f);

        const float horizontal = std::abs(x) / tanX;
        const float vertical = std::abs(y) / tanY;

        const float distance = padding * std::max(horizontal, vertical);
        requiredDistance = std::max(requiredDistance, isOrthographic_ ? distance : distance - z);
        halfDepth = std::max(halfDepth, std::abs(z));
    }

    if (!isOrthographic_) {
        // Keep the frontmost corner beyond the adaptive near plane.
        requiredDistance = std::max(requiredDistance, halfDepth + 1.01f * std::min(nearPlane_, halfDepth));
    }

    if (extents == glm::vec3(0.0f)) {
        requiredDistance = std::max(requiredDistance, distance_);
    }

    const float maxDistance = std::max(maxDistance_, requiredDistance * 2.0f);
    const float farDepth = (maxDistance + halfDepth) * 1.1f;
    if (!std::isfinite(farDepth)) {
        return;
    }

    target_ = center;
    distance_ = requiredDistance;
    maxDistance_ = maxDistance;
    farPlane_ = std::max(farPlane_, farDepth);
}

void Camera3D::roll(float deltaAngleDegrees) {
    if (!std::isfinite(deltaAngleDegrees)) {
        return;
    }
    const glm::quat q = glm::angleAxis(glm::radians(deltaAngleDegrees), forward());
    orientation_ = glm::normalize(q * orientation_);
}

void Camera3D::resetToHome(const AABB& bound) {
    setStandardView(StandardView::FrontTopRight);
    fitAll(bound);
}

void Camera3D::setTarget(glm::vec3 target) {
    if (isFinite(target)) {
        target_ = target;
    }
}

std::optional<ProjectedPoint> Camera3D::worldToScreen(glm::vec3 point) const {
    // World -> clip
    const glm::vec4 clip = viewProjectionMatrix() * glm::vec4(point, 1.0f);

    if (!std::isfinite(clip.w) || clip.w <= 0.0f || std::abs(clip.z) > clip.w) {
        return std::nullopt;
    }

    // Clip -> ndc
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;

    ProjectedPoint pp;

    // ndc -> screen
    pp.screen = {
        (ndc.x + 1.0f) * 0.5f * viewport_.logicalWidth,
        (1.0f - ndc.y) * 0.5f * viewport_.logicalHeight
    };
    pp.depth = ndc.z;

    if (!std::isfinite(pp.screen.x) || !std::isfinite(pp.screen.y) || !std::isfinite(pp.depth)) {
        return std::nullopt;
    }
    return pp;
}

glm::vec3 Camera3D::screenOffsetAtTarget(glm::vec2 point) const {
    const float dx = point.x - viewport_.logicalWidth * 0.5f;
    const float dy = viewport_.logicalHeight * 0.5f - point.y;
    return (dx * right() + dy * up()) * worldUnitsPerPixel();
}

Ray Camera3D::screenPointToRay(glm::vec2 point) const {
    const glm::vec3 offset = screenOffsetAtTarget(point);
    // Construct the endpoints analytically. Inverting a float projection loses
    // the far endpoint when the ratio of far to near becomes large.
    const float nearDepth = nearClip();
    if (isOrthographic_) {
        return {position() + offset + nearDepth * forward(), forward(), farPlane_ - nearDepth};
    }

    const glm::vec3 step = forward() + offset / distance_;
    const float length = glm::length(step);
    return {position() + nearDepth * step, step / length, (farPlane_ - nearDepth) * length};
}

glm::vec3 Camera3D::forward() const {
    return orientation_ * glm::vec3(0, 0, -1);
}

glm::vec3 Camera3D::right() const {
    return orientation_ * glm::vec3(1, 0, 0);
}

glm::vec3 Camera3D::up() const {
    return orientation_ * glm::vec3(0, 1, 0);
}

glm::mat4 Camera3D::viewMatrix() const {
    // Use the known rotation even if position() and target_ round to the same float.
    glm::mat4 view = glm::mat4_cast(glm::conjugate(orientation_));
    view[3].z = -distance_;
    return glm::translate(view, -target_);
}

float Camera3D::nearClip() const {
    return isOrthographic_ ? -farPlane_ : std::min(nearPlane_, 0.5f * distance_);
}

glm::mat4 Camera3D::projectionMatrix() const {
    const float aspect = aspectRatio();

    if (isOrthographic_) {
        const float halfH = distance_ * std::tan(glm::radians(fov_) * 0.5f);
        const float halfW = halfH * aspect;

        return glm::ortho(-halfW, halfW, -halfH, halfH, nearClip(), farPlane_);
    }

    return glm::perspective(glm::radians(fov_), aspect, nearClip(), farPlane_);
}

glm::mat4 Camera3D::viewProjectionMatrix() const {
    return projectionMatrix() * viewMatrix();
}

void Camera3D::setPerspective() {
    isOrthographic_ = false;
}

void Camera3D::setOrthographic() {
    isOrthographic_ = true;
}

}  // namespace render

