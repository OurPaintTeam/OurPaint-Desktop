#include <gtest/gtest.h>

#include "RenderScene.h"

namespace {

using namespace render;

Edge edgeAt(float x) {
    return {.start = {x, 0, 0}, .end = {x, 1, 0}, .style = {}};
}

Point pointAt(float x) {
    return {.position = {x, 0, 0}, .style = {}};
}

TEST(RenderScene, CompilesMixedLayersInOrderWithSeparateInstanceRanges) {
    RenderScene scene;
    const auto middle = scene.createLayer({.order = 10, .depthMode = DepthMode::AlwaysOnTop});
    const auto last = scene.createLayer({.order = 10, .space = CoordinateSpace::Screen});
    const auto first = scene.createLayer({.order = -1});
    scene.createLayer();
    scene.addEdge(last, edgeAt(3));
    scene.addEdge(middle, edgeAt(1));
    scene.addEdge(middle, edgeAt(2));
    scene.addPoint(middle, pointAt(5));
    scene.addPoint(first, pointAt(4));

    const auto& data = scene.renderData();
    ASSERT_EQ(data.layers.size(), 3u);
    EXPECT_EQ(data.layers[0].edges.count, 0u);
    EXPECT_EQ(data.layers[0].points.first, 0u);
    EXPECT_EQ(data.layers[0].points.count, 1u);
    EXPECT_EQ(data.layers[1].depthMode, DepthMode::AlwaysOnTop);
    EXPECT_EQ(data.layers[1].edges.first, 0u);
    EXPECT_EQ(data.layers[1].edges.count, 2u);
    EXPECT_EQ(data.layers[1].points.first, 1u);
    EXPECT_EQ(data.layers[1].points.count, 1u);
    EXPECT_EQ(data.layers[2].space, CoordinateSpace::Screen);
    EXPECT_EQ(data.layers[2].edges.first, 2u);
    EXPECT_EQ(data.layers[2].edges.count, 1u);
    EXPECT_EQ(data.layers[2].points.count, 0u);
    ASSERT_EQ(data.edgeInstances.size(), 3u);
    ASSERT_EQ(data.pointInstances.size(), 2u);
    EXPECT_EQ(data.edgeInstances[0].a[0], 1);
    EXPECT_EQ(data.edgeInstances[1].a[0], 2);
    EXPECT_EQ(data.edgeInstances[2].a[0], 3);
    EXPECT_EQ(data.pointInstances[0].position[0], 4);
    EXPECT_EQ(data.pointInstances[1].position[0], 5);

    ASSERT_TRUE(scene.setLayerStyle(last, {.order = -2}));
    EXPECT_EQ(scene.renderData().edgeInstances.front().a[0], 3);
    EXPECT_EQ(scene.renderData().layers.back().edges.first, 1u);
}

TEST(RenderScene, HidingPreservesIdsAndRestoresEditedContents) {
    RenderScene scene;
    const auto layer = scene.createLayer();
    const auto edge = scene.addEdge(layer, edgeAt(1));
    const auto point = scene.addPoint(layer, pointAt(2));
    ASSERT_EQ(scene.renderData().layers.size(), 1u);
    ASSERT_TRUE(scene.setLayerVisible(layer, false));
    EXPECT_TRUE(scene.renderData().layers.empty());
    EXPECT_TRUE(scene.renderData().edgeInstances.empty());
    EXPECT_TRUE(scene.renderData().pointInstances.empty());
    ASSERT_TRUE(scene.updateEdge(edge, edgeAt(3)));
    ASSERT_TRUE(scene.updatePoint(point, pointAt(4)));
    EXPECT_TRUE(scene.renderData().layers.empty());
    ASSERT_TRUE(scene.setLayerVisible(layer, true));
    ASSERT_EQ(scene.renderData().edgeInstances.size(), 1u);
    ASSERT_EQ(scene.renderData().pointInstances.size(), 1u);
    EXPECT_EQ(scene.renderData().edgeInstances.front().a[0], 3);
    EXPECT_EQ(scene.renderData().pointInstances.front().position[0], 4);
}

TEST(RenderScene, ClearAndRemoveInvalidateOnlyTheAffectedIds) {
    RenderScene scene;
    const auto preview = scene.createLayer({.space = CoordinateSpace::Screen});
    const auto geometry = scene.createLayer();
    const auto point = scene.addPoint(preview, pointAt(1));
    const auto edge = scene.addEdge(preview, edgeAt(2));
    const auto other = scene.addEdge(geometry, edgeAt(3));
    ASSERT_TRUE(scene.clearLayer(preview));
    EXPECT_FALSE(scene.updatePoint(point, pointAt(4)));
    EXPECT_FALSE(scene.removeEdge(edge));
    EXPECT_TRUE(scene.updateEdge(other, edgeAt(5)));
    const auto replacement = scene.addPoint(preview, pointAt(6));
    ASSERT_TRUE(replacement);
    ASSERT_EQ(scene.renderData().layers.size(), 2u);
    EXPECT_EQ(scene.renderData().layers.front().space, CoordinateSpace::Screen);
    ASSERT_TRUE(scene.removeLayer(preview));
    EXPECT_FALSE(scene.removePoint(replacement));
    EXPECT_FALSE(scene.addPoint(preview, pointAt(7)));
    EXPECT_FALSE(scene.addEdge(preview, edgeAt(8)));
    EXPECT_FALSE(scene.removeLayer(preview));
    ASSERT_EQ(scene.renderData().layers.size(), 1u);
    scene.clear();
    EXPECT_TRUE(scene.renderData().layers.empty());
    EXPECT_NE(scene.createLayer(), geometry);
    EXPECT_FALSE(scene.removeEdge(other));
}

TEST(RenderScene, DirectBatchesAndSceneEditsUseDistinctEdgeRevisions) {
    RenderScene scene;
    const auto edge = scene.addEdge(scene.createLayer(), edgeAt(1));
    const auto initialRevision = scene.renderData().edgeRevision;

    RenderData batch;
    batch.edgeRevision = RenderData::nextRevision();
    EXPECT_NE(batch.edgeRevision, 0u);
    EXPECT_NE(batch.edgeRevision, initialRevision);
    EXPECT_EQ(scene.renderData().edgeRevision, initialRevision);

    ASSERT_TRUE(scene.updateEdge(edge, edgeAt(2)));
    EXPECT_NE(scene.renderData().edgeRevision, batch.edgeRevision);
    EXPECT_NE(scene.renderData().edgeRevision, initialRevision);
}

TEST(RenderScene, RevisionsTrackEachBufferIndependentlyAcrossScenes) {
    RenderScene scene;
    const auto layer = scene.createLayer();
    scene.addEdge(layer, edgeAt(1));
    const auto point = scene.addPoint(layer, pointAt(2));
    const auto edgeRevision = scene.renderData().edgeRevision;
    const auto pointRevision = scene.renderData().pointRevision;
    EXPECT_NE(edgeRevision, 0u);
    EXPECT_NE(pointRevision, 0u);
    ASSERT_TRUE(scene.setLayerStyle(layer, {.depthMode = DepthMode::AlwaysOnTop, .space = CoordinateSpace::Screen}));
    EXPECT_EQ(scene.renderData().layers.front().space, CoordinateSpace::Screen);
    EXPECT_EQ(scene.renderData().edgeRevision, edgeRevision);
    EXPECT_EQ(scene.renderData().pointRevision, pointRevision);

    RenderScene copy = scene;
    ASSERT_TRUE(scene.updatePoint(point, pointAt(3)));
    ASSERT_TRUE(copy.updatePoint(point, pointAt(4)));
    EXPECT_EQ(scene.renderData().edgeRevision, edgeRevision);
    EXPECT_NE(scene.renderData().pointRevision, pointRevision);
    EXPECT_NE(scene.renderData().pointRevision, copy.renderData().pointRevision);
}

}  // namespace
