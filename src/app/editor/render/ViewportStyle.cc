#include "ViewportStyle.h"

namespace app {

ViewportStyle ViewportStyle::makeDefault() {
    ViewportStyle style;

    style.baseMarker = {{63.0f / 255.0f, 72.0f / 255.0f, 204.0f / 255.0f, 1.0f}, 3.0f, 0.5f};
    style.selectedMarker = {{0.0f, 1.0f, 1.0f, 1.0f}, 4.0f, 0.5f};
    style.overlayMarker = style.baseMarker;
    style.constructionColor = style.baseMarker.color;

    style.baseLine = {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f, 0.5f};
    style.selectedLine = {style.selectedMarker.color, 1.5f, 0.5f};
    style.overlayLine = style.baseLine;
    style.specialLine = {{0.5f, 0.5f, 0.5f, 0.4f}, 0.5f};
    style.baseCircle = style.baseLine;
    style.selectedCircle = style.selectedLine;
    style.overlayCircle = style.overlayLine;

    {
        style.constraintHoverColor = {1.0f, 127.0f / 255.0f, 39.0f / 255.0f, 1.0f};
        style.constraintMarker.stroke.color = {1.0f, 127.0f / 255.0f, 39.0f / 255.0f, 1.0f};
        style.constraintMarker.stroke.halfWidth = 0.75f;
        style.constraintMarker.stroke.featherPx = 0.75f;
        style.constraintMarker.point.color = style.constraintMarker.stroke.color;
    }

    {
        style.snapFeedback.marker.color = {0.8f, 0.1f, 0.6f, 1.0f};
        style.snapFeedback.marker.halfWidth = 0.75f;
        style.snapFeedback.marker.featherPx = 1.0f;

        style.snapFeedback.referencePoint.color = style.snapFeedback.marker.color;
        style.snapFeedback.referencePoint.radiusPx = 6.0f;
        style.snapFeedback.referencePoint.featherPx = 1.0f;

        style.snapFeedback.referenceCurve.color = style.snapFeedback.marker.color;
        style.snapFeedback.referenceCurve.halfWidth = 1.0f;
        style.snapFeedback.referenceCurve.featherPx = 1.0f;

        style.snapFeedback.guide.color = {0.6f, 0.2f, 0.6f, 0.8f};
        style.snapFeedback.guide.halfWidth = 0.5f;
        style.snapFeedback.guide.featherPx = 1.0f;
    }

    {
        style.windowSelectionRect.stroke.color = {0.2f, 0.5f, 1.0f, 0.9f};
        style.windowSelectionRect.stroke.halfWidth = 1.0f;
        style.windowSelectionRect.fill = {0.2f, 0.5f, 1.0f, 0.12f};

        style.crossingSelectionRect.stroke.color = {0.1f, 0.65f, 0.3f, 0.9f};
        style.crossingSelectionRect.stroke.halfWidth = 1.0f;
        style.crossingSelectionRect.fill = {0.1f, 0.65f, 0.3f, 0.12f};
    }

    {
        style.gridMinorColor = {0.13f, 0.15f, 0.18f, 0.2f};
        style.gridMajorColor = {0.24f, 0.28f, 0.33f, 0.6f};
        style.gridAxisColor = {0.43f, 0.48f, 0.54f, 1.0f};
    }

    return style;
}

} // namespace app
