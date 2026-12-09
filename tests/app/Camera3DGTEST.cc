#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>

#include "Camera3D.h"

namespace {

using render::AABB;
using render::Camera3D;
using render::StandardView;

TEST(Camera3D, StandardViewsUseZUpAndPreserveTargetAndScale) {
    constexpr std::array<glm::vec3, 26> offsets{{
        {0, -1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0},
        {0, -1, 1}, {0, -1, -1}, {1, -1, 0}, {-1, -1, 0},
        {0, 1, 1}, {0, 1, -1}, {1, 1, 0}, {-1, 1, 0},
        {1, 0, 1}, {-1, 0, 1}, {1, 0, -1}, {-1, 0, -1},
        {1, -1, 1}, {-1, -1, 1}, {1, -1, -1}, {-1, -1, -1},
        {1, 1, 1}, {-1, 1, 1}, {1, 1, -1}, {-1, 1, -1}
    }};
    Camera3D camera;
    const glm::vec3 target{2, -3, 4};
    camera.setTarget(target);
    const float distance = glm::distance(camera.position(), target);

    for (std::size_t i = 0; i < offsets.size(); ++i) {
        SCOPED_TRACE(i);
        const auto view = static_cast<StandardView>(i);
        camera.setStandardView(view);
        const glm::vec3 normal = glm::normalize(offsets[i]);
        EXPECT_LT(glm::distance(camera.position(), target + distance * normal), 1e-5f);
        EXPECT_LT(glm::distance(camera.forward(), -normal), 1e-5f);
        if (view == StandardView::Top || view == StandardView::Bottom) {
            EXPECT_NEAR(camera.up().y, normal.z, 1e-5f);
        } else {
            EXPECT_NEAR(camera.right().z, 0.0f, 1e-5f);
            EXPECT_GT(camera.up().z, 0.0f);
        }
    }
}

TEST(Camera3D, HomeFitsAllCornersInTheFinalOrientation) {
    const AABB bounds{{-2, -100, -1}, {6, 300, 3}};
    for (bool perspective : {false, true}) {
        Camera3D camera;
        camera.setViewport(600, 900);
        if (perspective) {
            camera.setPerspective();
        }
        camera.setStandardView(StandardView::Front);
        camera.resetToHome(bounds);
        EXPECT_LT(glm::distance(camera.forward(), glm::normalize(glm::vec3(-1, 1, -1))), 1e-5f);
        for (float x : {bounds.min.x, bounds.max.x}) {
            for (float y : {bounds.min.y, bounds.max.y}) {
                for (float z : {bounds.min.z, bounds.max.z}) {
                    const auto p = camera.worldToScreen({x, y, z});
                    ASSERT_TRUE(p);
                    EXPECT_LE(std::abs(p->screen.x - 300.0f), 300.0f / 1.1f + 0.01f);
                    EXPECT_LE(std::abs(p->screen.y - 450.0f), 450.0f / 1.1f + 0.01f);
                }
            }
        }
    }
}

TEST(Camera3D, LogicalPanAndClampedZoomKeepTheCursorAnchor) {
    for (bool perspective : {false, true}) {
        Camera3D camera;
        camera.setViewport(1000, 600, 2.0);
        if (perspective) {
            camera.setPerspective();
        }
        camera.pan(150, -80);
        const glm::vec2 cursor{650, 220};
        for (float factor : {1.0f, 0.5f, 1000.0f}) {
            camera.zoomToCursor(factor, cursor);
            const auto p = camera.worldToScreen(glm::vec3(0));
            ASSERT_TRUE(p);
            EXPECT_LT(glm::distance(p->screen, cursor), 0.01f);
        }
    }
}

TEST(Camera3D, RayPassesThroughProjectedPointAfterOrbitAndRoll) {
    for (bool perspective : {false, true}) {
        Camera3D camera;
        camera.setViewport(960, 540, 1.5);
        if (perspective) {
            camera.setPerspective();
        }
        camera.orbit(37, -64);
        camera.roll(23);
        const glm::vec3 point{0.6f, -0.3f, 0.4f};
        const auto p = camera.worldToScreen(point);
        ASSERT_TRUE(p);
        const auto ray = camera.screenPointToRay(p->screen);
        const float t = glm::dot(point - ray.origin, ray.direction);
        EXPECT_NEAR(glm::length(ray.direction), 1.0f, 1e-5f);
        EXPECT_GE(t, 0.0f);
        EXPECT_LE(t, ray.tMax);
        EXPECT_LT(glm::distance(ray.origin + t * ray.direction, point), 0.003f);
    }
}

TEST(Camera3D, PerspectiveRetainsAValidRayAcrossZoomLimits) {
    Camera3D camera;
    camera.setViewport(800, 600);
    camera.setPerspective();
    camera.fitAll({glm::vec3(-10000), glm::vec3(10000)});
    for (float factor : {10.0f, 1e-10f}) {
        camera.zoom(factor);
        ASSERT_TRUE(camera.worldToScreen(glm::vec3(0)));
        const auto ray = camera.screenPointToRay({400, 300});
        EXPECT_TRUE(std::isfinite(ray.tMax));
        EXPECT_GT(ray.tMax, glm::length(ray.origin));
        EXPECT_LT(glm::distance(ray.direction, camera.forward()), 1e-5f);
    }
}

TEST(Camera3D, RejectsInvalidPlaneAndClippedPoints) {
    Camera3D camera;
    camera.setPerspective();
    const glm::vec3 eye = camera.position();
    camera.alignToPlane({1, 2, 3}, {1, 0, 0}, {2, 0, 0});
    camera.fitAll({glm::vec3(0), glm::vec3(std::numeric_limits<float>::infinity())});
    EXPECT_EQ(camera.position(), eye);
    EXPECT_FALSE(camera.worldToScreen(eye - camera.forward()));
    EXPECT_FALSE(camera.worldToScreen(eye + 0.05f * camera.forward()));
    EXPECT_FALSE(camera.worldToScreen(eye + 6000.0f * camera.forward()));
}

}  // namespace
