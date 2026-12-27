#include "CompressorExample.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "imgui.h"

namespace render {
namespace {

constexpr std::array kPresets{100'000, 500'000, 1'000'000, 2'000'000, 5'000'000, 10'000'000};
constexpr std::array kLabels{"100k", "500k", "1M", "2M", "5M", "10M"};

}  // namespace

void CompressorExample::resetCamera(Camera& camera) {
    camera.setTarget({-0.1f, 0.0f, 0.0f});
    camera.setStandardView(StandardView::Front);
    camera.orbit(-42.0f, -17.0f);
    // Keep the entire rotor in frame even when looking down the shaft.
    camera.zoom(std::max(4.4f, 5.1f / camera.aspectRatio()) / camera.distance());
}

void CompressorExample::selectCount(int count) {
    segments_ = std::clamp(count, kPresets.front(), kPresets.back());
    input_ = segments_;
}

void CompressorExample::processInput() {
    if (ImGui::GetIO().WantCaptureKeyboard) {
        return;
    }
    for (int i = 0; i < static_cast<int>(kPresets.size()); ++i) {
        if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false)) {
            selectCount(kPresets[i]);
        }
    }
}

void CompressorExample::drawControls() {
    ImGui::TextDisabled("Edge presets [1-6]");
    for (std::size_t i = 0; i < kPresets.size(); ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        if (ImGui::Button(kLabels[i])) {
            selectCount(kPresets[i]);
        }
    }
    ImGui::SetNextItemWidth(150.0f);
    const bool enter = ImGui::InputInt("##segments", &input_, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetItemTooltip("100 000 to 10 000 000 edges");
    ImGui::SameLine();
    if (ImGui::Button("Apply") || enter) {
        selectCount(input_);
    }
}

const RenderData& CompressorExample::renderData() {
    if (data_.edgeInstances.size() != static_cast<std::size_t>(segments_)) {
        rebuild();
    }
    return data_;
}

void CompressorExample::rebuild() {
    constexpr float pi = std::numbers::pi_v<float>;
    constexpr float tau = 2.0f * pi;
    struct Stage {
        int blades;
        float radius;
        float hub;
        glm::vec3 rootColor;
        glm::vec3 middleColor;
        glm::vec3 tipColor;
    };
    const std::array<Stage, 3> stages{{
        {16, 1.00f, 0.255f, {14, 58, 112}, {36, 132, 215}, {17, 162, 175}},
        {20, 0.85f, 0.271f, {6, 90, 103}, {19, 151, 144}, {62, 187, 111}},
        {24, 0.72f, 0.280f, {154, 52, 10}, {232, 95, 14}, {255, 158, 53}},
    }};

    // Fill one contiguous batch without allocating an ID and a tree node for every segment.
    data_ = {};
    data_.edgeInstances.reserve(segments_);

    // At 1M: 60 blades x 60 sections, plus 100 rings each on three hubs and the shaft, all with 250 edges.
    const float scale = std::sqrt(segments_ / 1'000'000.0f);
    const int sections = static_cast<int>(std::round(60 * scale));
    const int rings = static_cast<int>(std::round(100 * scale));
    int profileCount = rings;
    for (const auto& stage : stages) {
        profileCount += stage.blades * sections + rings;
    }

    // Spread the remainder across profiles so even non-round budgets produce exactly the requested count.
    int remainder = 0;
    const auto addProfile = [&](const glm::vec3& color, float width, const auto& position) {
        remainder += segments_;
        const int steps = remainder / profileCount;
        remainder %= profileCount;
        const auto channel = [](float c) { return static_cast<std::uint8_t>(std::round(c)); };
        const auto first = position(0.0f);
        auto a = first;
        for (int i = 1; i <= steps; ++i) {
            const auto b = i == steps ? first : position(tau * i / steps);
            data_.edgeInstances.push_back({
                .a = {a.x, a.y, a.z},
                .b = {b.x, b.y, b.z},
                .phasePx = 0.0f,
                .halfWidthPx = width,
                .periodPx = 0.0f,
                .featherPx = 0.5f,
                .rgba = {channel(color.r), channel(color.g), channel(color.b), 255},
                .patternLayer = static_cast<std::uint32_t>(StipplePattern::CONTINUOUS),
            });
            a = b;
        }
    };

    const auto addRing = [&](float x, float radius, float shade, float width) {
        const auto color = glm::mix(glm::vec3(57, 89, 130), glm::vec3(165, 190, 211), shade);
        addProfile(color, width, [=](float angle) { return glm::vec3(x, radius * std::cos(angle), radius * std::sin(angle)); });
    };

    for (std::size_t j = 0; j < stages.size(); ++j) {
        const Stage& stage = stages[j];
        const float x = (static_cast<float>(j) - 1.0f) * 1.24f;
        const float spacing = tau / stage.blades;
        for (int blade = 0; blade < stage.blades; ++blade) {
            for (int i = 0; i < sections; ++i) {
                const float t = static_cast<float>(i) / (sections - 1);
                const float r = std::lerp(stage.hub, stage.radius, t);
                const float angle = spacing * (blade + 0.27f * static_cast<float>(j)) + 0.17f * t * t + 0.06f * t;
                const float pitch = glm::radians(66.0f - 38.0f * t);
                const float sinPitch = std::sin(pitch);
                const float cosPitch = std::cos(pitch);
                const float chord = spacing * r * (1.90f - 0.94f * t);
                const float shade = 0.10f + 0.79f * t + 0.07f * std::cos(angle - 1.0f);
                const auto color =
                    shade < 0.5f ? glm::mix(stage.rootColor, stage.middleColor, 2 * shade) : glm::mix(stage.middleColor, stage.tipColor, 2 * shade - 1);
                const bool rim = i == 0 || i == sections - 1;
                // Wrap the twisted, cambered section onto the cylinder at radius r.
                addProfile(color, rim ? 1.7f : 1.0f, [&](float u) {
                    const float s = 0.5f * (1.0f - std::cos(u));
                    const float along = (s - 0.5f) * chord;
                    const float height = (0.115f * std::sin(pi * s) + 0.068f * (1.3f - 0.68f * s) * std::sin(u)) * chord;
                    const float axial = x + along * sinPitch + height * cosPitch + 0.10f * t * t;
                    const float phi = angle + (along * cosPitch - height * sinPitch) / r;
                    return glm::vec3(axial, r * std::cos(phi), r * std::sin(phi));
                });
            }
        }

        for (int i = 0; i < rings; ++i) {
            const float t = static_cast<float>(i) / (rings - 1);
            const float taper = std::max(0.0f, std::sin(pi * t));
            const auto groove = [](float d) { return std::exp(-1000.0f * d * d); };
            const float radius = stage.hub * (0.90f + 0.10f * std::pow(taper, 0.35f) - 0.13f * groove(t - 0.19f) - 0.08f * groove(t - 0.84f));
            addRing(x + (t - 0.5f) * 0.49f, radius, 0.18f + 0.62f * taper * taper, i % 12 == 0 ? 1.5f : 0.9f);
        }
    }
    for (int i = 0; i < rings; ++i) {
        const float t = static_cast<float>(i) / (rings - 1);
        const float wave = std::cos(tau * 3 * t);
        addRing(std::lerp(-1.79f, 1.79f, t), 0.106f + 0.019f * wave, 0.60f + 0.23f * wave, 1.0f);
    }

    data_.layers.push_back({.edges = {0, data_.edgeInstances.size()}, .points = {}, .texts = {}});
    data_.edgeRevision = RenderData::nextRevision();
}

}  // namespace render
