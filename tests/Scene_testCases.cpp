#include "Game-Engine/Scene.hpp"
#include "Game-Engine/Script.hpp"

#include <gtest/gtest.h>

namespace GE_tests
{

TEST(SceneTest, insertionRemapsHierarchyAndAttachesRootsWithoutChangingLocalTransforms)
{
    GE::Scene source("source");
    auto root = source.newEntity("root");
    root.emplace<GE::TransformComponent>().position = {2.0f, 0.0f, 0.0f};
    auto child = source.newEntity("child");
    child.emplace<GE::TransformComponent>().position = {0.0f, 3.0f, 0.0f};
    root.addChild(child);
    auto camera = source.newEntity("camera");
    camera.emplace<GE::CameraComponent>();
    source.setActiveCamera(camera.entityId);
    root.updateTransformHierarchy();

    GE::Scene destination("destination");
    auto parent = destination.newEntity("parent");
    parent.emplace<GE::TransformComponent>().position = {10.0f, 0.0f, 0.0f};
    destination.setActiveCamera(parent.entityId);
    parent.updateTransformHierarchy();
    const auto ids = destination.insert(source, parent.entityId);
    ASSERT_EQ(ids.size(), 3u);
    EXPECT_EQ(destination.ecsRegistry().entityCount(), 4u);
    GE::Entity copiedRoot{&destination.ecsRegistry(), ids.at(root.entityId)};
    GE::Entity copiedChild{&destination.ecsRegistry(), ids.at(child.entityId)};
    GE::Entity copiedCamera{&destination.ecsRegistry(), ids.at(camera.entityId)};
    EXPECT_NE(copiedRoot.entityId, root.entityId);
    EXPECT_EQ(copiedRoot.parent(), parent);
    EXPECT_EQ(copiedChild.parent(), copiedRoot);
    EXPECT_EQ(copiedCamera.parent(), parent);
    EXPECT_EQ(copiedRoot.get<GE::TransformComponent>().position, root.get<GE::TransformComponent>().position);
    EXPECT_EQ(copiedChild.get<GE::TransformComponent>().position, child.get<GE::TransformComponent>().position);
    EXPECT_EQ(glm::vec3(copiedChild.worldTransform()[3]), glm::vec3(12.0f, 3.0f, 0.0f));
    EXPECT_EQ(destination.name(), "destination");
    EXPECT_EQ(destination.activeCamera(), parent);
    EXPECT_FALSE(root.parent());
    EXPECT_EQ(child.parent(), root);
    EXPECT_EQ(source.activeCamera(), camera);
}

TEST(SceneTest, repeatedTopLevelInsertionsAreIndependentAndEmptyScenesAreValid)
{
    GE::Scene source("source");
    const auto id = source.ecsRegistry().newEntityID();
    source.ecsRegistry().emplace<GE::ParentComponent>(id); // An empty parent link is still a root.
    GE::Scene destination("destination");
    const auto first = destination.insert(source);
    const auto second = destination.insert(source);
    EXPECT_NE(first.at(id), second.at(id));
    EXPECT_FALSE((GE::Entity{&destination.ecsRegistry(), first.at(id)}.parent()));
    EXPECT_FALSE((GE::Entity{&destination.ecsRegistry(), second.at(id)}.parent()));
    EXPECT_FALSE(destination.ecsRegistry().has<GE::NameComponent>(first.at(id)));
    EXPECT_EQ(destination.ecsRegistry().entityCount(), 2u);
    EXPECT_TRUE(destination.insert(GE::Scene("empty")).empty());
    EXPECT_EQ(destination.ecsRegistry().entityCount(), 2u);
}

TEST(SceneTest, transformsPassThroughNodesWithoutTransformComponents)
{
    GE::Scene source("source");
    const auto root = source.ecsRegistry().newEntityID();
    GE::Entity group{&source.ecsRegistry(), root};
    auto child = source.newEntity("child");
    child.emplace<GE::TransformComponent>().position = {0.0f, 3.0f, 0.0f};
    group.addChild(child);
    GE::Scene destination("destination");
    auto ancestor = destination.newEntity("ancestor");
    ancestor.emplace<GE::TransformComponent>().position = {10.0f, 0.0f, 0.0f};
    auto parent = destination.newEntity("parent");
    ancestor.addChild(parent);
    ancestor.updateTransformHierarchy();
    const auto ids = destination.insert(source, parent.entityId);
    GE::Entity copy{&destination.ecsRegistry(), ids.at(child.entityId)};
    EXPECT_EQ(glm::vec3(copy.worldTransform()[3]), glm::vec3(10.0f, 3.0f, 0.0f));
    copy.get<GE::TransformComponent>().position.y = 4.0f;
    copy.updateTransformHierarchy();
    EXPECT_EQ(glm::vec3(copy.worldTransform()[3]), glm::vec3(10.0f, 4.0f, 0.0f));
}

TEST(SceneTest, snapshotAndInsertionClearRuntimeScriptsButOrdinaryCopyRetainsThem)
{
    GE::Scene source("source");
    auto entity = source.newEntity("script");
    auto instance = std::make_shared<GE::Script>();
    entity.emplace<GE::ScriptComponent>(GE::ScriptComponent{
        .name = "script", .parameters = {{"value", 7.0f}}, .instance = instance
    });
    source.setActiveCamera(entity.entityId);
    auto copy = source;
    EXPECT_EQ(copy.ecsRegistry().get<GE::ScriptComponent>(entity.entityId).instance, instance);
    auto snapshot = source.snapshot();
    EXPECT_FALSE(snapshot.ecsRegistry().get<GE::ScriptComponent>(entity.entityId).instance);
    EXPECT_EQ(snapshot.activeCamera()->registry, &snapshot.ecsRegistry());
    GE::Scene destination("destination");
    const auto ids = destination.insert(source);
    const auto& script = destination.ecsRegistry().get<GE::ScriptComponent>(ids.at(entity.entityId));
    EXPECT_FALSE(script.instance);
    EXPECT_EQ(script.name, "script");
    EXPECT_EQ(std::get<float>(script.parameters.at(0).second), 7.0f);
    EXPECT_EQ(entity.get<GE::ScriptComponent>().instance, instance);
    EXPECT_FALSE(destination.activeCamera());
}

}
