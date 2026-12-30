#include "../editor/yaml_convert/convert_project.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <map>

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
        .scenes = {source},
        .rootScene = root
    };
    const auto encoded = YAML::convert<GE_Editor::Project>::encode(project);
    const auto restored = YAML::Load(YAML::Dump(encoded)).as<GE_Editor::Project>();
    ASSERT_EQ(restored.scenes.size(), 1u);
    EXPECT_EQ(restored.scenes[0].name(), "source");
    EXPECT_EQ(restored.rootScene.name(), "root");
    EXPECT_EQ(restored.scenes[0].ecsRegistry().entityCount(), 1u);
    const auto& rootCopy = restored.rootScene;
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

TEST(ProjectSerializationTest, repeatedInsertionAndSaveDoNotChangeReusableSource)
{
    GE_Editor::Project project{
        .name = "project",
        .scenes = {GE::Scene("source")},
        .rootScene = GE::Scene("root")
    };
    auto entity = project.scenes.front().newEntity("mesh");
    entity.emplace<GE::MeshComponent>(GE::AssetHandle{.id = 42});
    for (std::size_t count = 1; count <= 3; ++count) {
        project.rootScene.insert(project.scenes.front());
        project = YAML::Load(YAML::Dump(YAML::convert<GE_Editor::Project>::encode(project))).as<GE_Editor::Project>();
        ASSERT_EQ(project.scenes.size(), 1u);
        EXPECT_EQ(project.scenes.front().ecsRegistry().entityCount(), 1u);
        EXPECT_EQ(project.rootScene.ecsRegistry().entityCount(), count);
    }
    project.rootScene = project.scenes.front().snapshot();
    project.rootScene.newEntity("root-only");
    EXPECT_EQ(project.scenes.front().ecsRegistry().entityCount(), 1u);
    EXPECT_EQ(project.rootScene.ecsRegistry().entityCount(), 2u);
}

TEST(ProjectSerializationTest, rootWithoutReusableScenesRoundTrips)
{
    GE_Editor::Project project{.name = "project", .rootScene = GE::Scene("root")};
    project.rootScene.newEntity("root-only");
    const auto restored = YAML::Load(YAML::Dump(YAML::convert<GE_Editor::Project>::encode(project))).as<GE_Editor::Project>();
    EXPECT_TRUE(restored.scenes.empty());
    EXPECT_EQ(restored.rootScene.ecsRegistry().entityCount(), 1u);
}

TEST(ProjectSerializationTest, exampleProjectsUseManagedMaterialDependencies)
{
    const auto root = std::filesystem::path(GE_TEST_RESOURCE_DIR).parent_path().parent_path();
    for (const auto* relativePath : {"examples/project1/project1.geproj", "examples/bistro/bistro.geproj"}) {
        SCOPED_TRACE(relativePath);
        const auto project = YAML::LoadFile((root / relativePath).string()).as<GE_Editor::Project>();
        std::map<GE::AssetID, const GE::VAssetLocation*> locations;
        for (const auto& [name, location, id, dependencies] : project.registeredAssets) {
            (void)name;
            (void)dependencies;
            ASSERT_TRUE(locations.emplace(id, &location).second);
        }
        for (const auto& [name, location, id, dependencies] : project.registeredAssets) {
            (void)id;
            SCOPED_TRACE(name);
            for (GE::AssetID child : dependencies) {
                if (std::holds_alternative<GE::AssetLocation<GE::Mesh>>(location)) {
                    if (child == GE::BUILT_IN_DEFAULT_MATERIAL_ID)
                        continue;
                    ASSERT_TRUE(locations.contains(child));
                    EXPECT_TRUE(std::holds_alternative<GE::AssetLocation<GE::Material>>(*locations.at(child)));
                }
                else if (std::holds_alternative<GE::AssetLocation<GE::Material>>(location)) {
                    if (child == GE::BUILT_IN_WHITE_TEXTURE_ID || child == GE::BUILT_IN_NORMAL_TEXTURE_ID)
                        continue;
                    ASSERT_TRUE(locations.contains(child));
                    EXPECT_TRUE(std::holds_alternative<GE::AssetLocation<gfx::Texture>>(*locations.at(child)));
                }
            }
        }
    }
}


}
