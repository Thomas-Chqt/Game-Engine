#include "../editor/yaml_convert/convert_project.hpp"

#include <gtest/gtest.h>

namespace GE_tests
{

TEST(ProjectSerializationTest, composedScenesAndManagedMaterialLocationsRoundTrip)
{
    GE::Scene source("source");
    auto mesh = source.newEntity("mesh");
    mesh.emplace<GE::TransformComponent>().position = {2.0f, 0.0f, 0.0f};
    mesh.emplace<GE::MeshComponent>(GE::AssetHandle{.id = 42});
    GE::Scene root("root");
    auto parent = root.newEntity("parent");
    parent.emplace<GE::TransformComponent>().position = {10.0f, 0.0f, 0.0f};
    parent.emplace<GE::CameraComponent>();
    root.setActiveCamera(parent.entityId);
    const auto ids = root.insert(source, parent.entityId);
    GE_Editor::Project project{
        .name = "project",
        .registeredAssets = {
            {"mesh", GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{"asset.gltf", 0}), 42, {43}},
            {"material", GE::VAssetLocation(GE::AssetLocation<GE::Material>{"asset.gltf", 0}), 43, {1}}
        },
        .scenes = {source, root},
        .startSceneName = "root",
        .editedSceneName = "source"
    };
    const auto encoded = YAML::convert<GE_Editor::Project>::encode(project);
    const auto restored = YAML::Load(YAML::Dump(encoded)).as<GE_Editor::Project>();
    ASSERT_EQ(restored.scenes.size(), 2u);
    EXPECT_EQ(restored.scenes[0].name(), "source");
    EXPECT_EQ(restored.scenes[1].name(), "root");
    EXPECT_EQ(restored.startSceneName, "root");
    EXPECT_EQ(restored.editedSceneName, "source");
    const auto& rootCopy = restored.scenes[1];
    EXPECT_EQ(rootCopy.activeCamera()->entityId, parent.entityId);
    GE::const_Entity childCopy{&rootCopy.ecsRegistry(), ids.at(mesh.entityId)};
    EXPECT_EQ(childCopy.parent()->entityId, parent.entityId);
    EXPECT_EQ(childCopy.get<GE::TransformComponent>().position, glm::vec3(2.0f, 0.0f, 0.0f));
    EXPECT_EQ(childCopy.get<GE::MeshComponent>().mesh.id, 42u);
    EXPECT_FALSE(childCopy.get<GE::MeshComponent>().mesh.lease);
    ASSERT_EQ(restored.registeredAssets.size(), 2u);
    EXPECT_TRUE(std::holds_alternative<GE::AssetLocation<GE::Material>>(std::get<1>(restored.registeredAssets[1])));
    EXPECT_EQ(std::get<2>(restored.registeredAssets[1]), 43u);
}

TEST(ProjectSerializationTest, legacyProjectRetainsMeshIdsAndCameraReferences)
{
    const auto project = YAML::Load(R"(
name: legacy
startScene: scene
editorCamera: {}
imguiSettings: ""
scenes:
  - name: scene
    activeCamera: 123
    entities:
      - entityId: 123
        components:
          - type: MeshComponent
            data: {id: 77}
)").as<GE_Editor::Project>();
    ASSERT_EQ(project.scenes.size(), 1u);
    const auto& scene = project.scenes.front();
    const auto camera = scene.activeCamera();
    ASSERT_TRUE(camera);
    EXPECT_EQ(camera->get<GE::MeshComponent>().mesh.id, 77u);
    EXPECT_FALSE(camera->get<GE::MeshComponent>().mesh.lease);
}

}
