# Shared editor/view code contains no Qt or ImGui dependencies.
add_library(ourpaint_editor STATIC
        render/RenderSceneBuilder.cc
        render/SketchPrimitives.cc
        render/snap/SnapFeedbackBuilder.cc
        render/constraints/ConstraintLayout.cc
        render/constraints/DimensionLayout.cc
        ViewportController.cc
        SketchEditor.cc
        SketchProjection.cc

        tool/PointTool.cc
        tool/LineTool.cc
        tool/CircleTool.cc
        tool/CursorTool.cc
        tool/NurbsTool.cc
        tool/ArcTool.cc
        tool/ConstraintTool.cc
        tool/ConstructionTool.cc
        tool/SnapTool.cc

        snap/algorithms/Alignment.cc
        snap/algorithms/CameraMetrics.cc
        snap/algorithms/Coincident.cc
        snap/algorithms/Direction.cc
        snap/algorithms/DirectionProjection.cc
        snap/algorithms/GeometryQueries.cc
        snap/algorithms/GeometryRefUtils.cc
        snap/algorithms/Intersection.cc
        snap/algorithms/Midpoint.cc
        snap/algorithms/SketchGeometryProvider.cc
        snap/algorithms/SnapCollectorUtils.cc
        snap/algorithms/SnapObjectUtils.cc
        snap/algorithms/Tangent.cc
        snap/RayEventResolver.cc
        snap/SnapCandidateSelector.cc
        snap/SnapSystem.cc

        pick/Picker.cc
        pick/Cpu3dPicker.cc
        SelectionModel.cc
        render/ViewportStyle.cc
)
target_compile_features(ourpaint_editor PUBLIC cxx_std_20)
target_include_directories(ourpaint_editor PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        pick
        render
        snap
        snap/algorithms
        tool
)
target_link_libraries(ourpaint_editor PUBLIC
        ourpaint_document
        ourpaint_render
        ourpaint_tessellation
        ourpaint_core
)
