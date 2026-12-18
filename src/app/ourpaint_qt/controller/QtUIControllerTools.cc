#include "QtUIControllerPrivate.h"

#include <variant>

namespace QtApp::Private {
std::optional<ToolId> toolIdForConstraint(const UI::ConstraintType constraint) {
    switch (constraint) {
        case UI::ConstraintType::Angle:
            return ToolId::Angle;
        case UI::ConstraintType::Coincident:
            return ToolId::Coincident;
        case UI::ConstraintType::Collinear:
            return ToolId::Collinear;
        case UI::ConstraintType::Concentric:
            return ToolId::Concentric;
        case UI::ConstraintType::CurvatureG1:
        case UI::ConstraintType::CurvatureG2:
        case UI::ConstraintType::CurvatureG3:
            return ToolId::Curvature;
        case UI::ConstraintType::Distance:
        case UI::ConstraintType::Radius:
            return ToolId::Distance;
        case UI::ConstraintType::Diameter:
            return std::nullopt;
        case UI::ConstraintType::Equal:
            return ToolId::Equal;
        case UI::ConstraintType::Fixed:
            return ToolId::Fix;
        case UI::ConstraintType::HorizontalDistance:
            return ToolId::HorizontalDistance;
        case UI::ConstraintType::Horizontal:
            return ToolId::Horizontal;
        case UI::ConstraintType::Midpoint:
            return ToolId::Midpoint;
        case UI::ConstraintType::Parallel:
            return ToolId::Parallel;
        case UI::ConstraintType::Perpendicular:
            return ToolId::Perpendicular;
        case UI::ConstraintType::Symmetric:
            return ToolId::Symmetric;
        case UI::ConstraintType::Tangent:
            return ToolId::Tangent;
        case UI::ConstraintType::VerticalDistance:
            return ToolId::VerticalDistance;
        case UI::ConstraintType::Vertical:
            return ToolId::Vertical;
    }
    return std::nullopt;
}

std::optional<ToolId> toolIdForSketchAction(const UI::SketchAction& action) {
    if (const auto* primitive = std::get_if<UI::PrimitiveType>(&action)) {
        switch (*primitive) {
            case UI::PrimitiveType::Point:
                return ToolId::Point;
            case UI::PrimitiveType::Line:
                return ToolId::Line;
            case UI::PrimitiveType::ArcThroughThreePoints:
                return ToolId::ArcByThreePoints;
            case UI::PrimitiveType::ArcByRadius:
                return ToolId::ArcByRadius;
            case UI::PrimitiveType::ArcByDiameter:
                return ToolId::ArcByDiameter;
            case UI::PrimitiveType::Ellipse:
                return std::nullopt;
            case UI::PrimitiveType::Nurbs:
                return ToolId::Nurbs;
            case UI::PrimitiveType::CircleByDiameter:
                return ToolId::CircleByDiameter;
            case UI::PrimitiveType::CircleByRadius:
                return ToolId::CircleByRadius;
            case UI::PrimitiveType::CircleThroughThreePoints:
                return ToolId::CircleByThreePoints;
            case UI::PrimitiveType::CircleThroughTwoPoints:
                return ToolId::CircleByTwoPoints;
            case UI::PrimitiveType::Polyline:
                return ToolId::Polyline;
            case UI::PrimitiveType::CircleTangentToTwoLines:
                return ToolId::CircleTangentTwoLines;
            case UI::PrimitiveType::CircleTangentToThreeLines:
                return ToolId::CircleTangentThreeLines;
        }
    }

    if (const auto* constraint = std::get_if<UI::ConstraintType>(&action)) {
        return toolIdForConstraint(*constraint);
    }

    if (const auto* sketchTool = std::get_if<UI::SketchToolType>(&action)) {
        switch (*sketchTool) {
            case UI::SketchToolType::Construction:
                return ToolId::Construction;
        }
    }

    return std::nullopt;
}

bool constraintNeedsParameterInput(const UI::ConstraintType constraint) {
    switch (constraint) {
        case UI::ConstraintType::Angle:
        case UI::ConstraintType::Distance:
        case UI::ConstraintType::HorizontalDistance:
        case UI::ConstraintType::Radius:
        case UI::ConstraintType::VerticalDistance:
            return true;
        default:
            return false;
    }
}
}  // namespace QtApp::Private
