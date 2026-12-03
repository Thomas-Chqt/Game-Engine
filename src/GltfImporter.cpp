#include "Game-Engine/GltfImporter.hpp"
#include "Game-Engine/Components.hpp"
#include "Game-Engine/Entity.hpp"
#include "Game-Engine/GltfAssetContainer.hpp"

#include <fastgltf/math.hpp>
#include <fastgltf/types.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <format>
#include <optional>
#include <tuple>
#include <utility>

namespace GE
{

namespace
{

std::string gltfNodeName(const fastgltf::Asset& asset, const std::filesystem::path& path, std::size_t nodeIndex)
{
    const fastgltf::Node& node = asset.nodes.at(nodeIndex);
    if (node.name.empty() == false)
        return std::string(node.name);
    if (node.meshIndex.has_value() && asset.meshes.at(*node.meshIndex).name.empty() == false)
        return std::string(asset.meshes.at(*node.meshIndex).name);
    return std::format("{}#node{}", path.stem().string(), nodeIndex);
}

std::tuple<glm::vec3, glm::quat, glm::vec3> gltfNodeLocalTransform(const fastgltf::Node& node)
{
    if (const fastgltf::TRS* nodeTRS = std::get_if<fastgltf::TRS>(&node.transform)) {
        const glm::vec3 position = glm::make_vec3(nodeTRS->translation.data());
        const glm::quat rotation(nodeTRS->rotation.w(), nodeTRS->rotation.x(), nodeTRS->rotation.y(), nodeTRS->rotation.z());
        const glm::vec3 scale = glm::make_vec3(nodeTRS->scale.data());
        return {position, rotation, scale};
    }

    if (const fastgltf::math::fmat4x4* nodeTransform = std::get_if<fastgltf::math::fmat4x4>(&node.transform)) {
        glm::vec3 position;
        glm::quat rotation;
        glm::vec3 scale;
        [[maybe_unused]] glm::vec3 skew;
        [[maybe_unused]] glm::vec4 perspective;
        glm::decompose(glm::make_mat4x4(nodeTransform->data()), scale, rotation, position, skew, perspective);
        return {position, rotation, scale};
    }

    std::unreachable();
}

} // namespace

GltfImporter::GltfImporter(const std::filesystem::path& path)
    : m_container(std::make_shared<GltfAssetContainer>(path))
    , m_scene(path.stem().string())
{
    stageAssets();
    stageScene();
}

void GltfImporter::stageScene()
{
    const auto& asset = m_container->asset();
    if (asset.scenes.empty())
        return;

    const auto& source = asset.defaultScene ? asset.scenes.at(*asset.defaultScene) : asset.scenes.front();
    auto createEntity = [&asset, &scene = m_scene, &path = m_container->path(), &meshes = m_meshes]
        (this auto&& self, std::size_t nodeIndex, std::optional<Entity> parent) -> Entity {
        const auto& node = asset.nodes.at(nodeIndex);
        Entity entity = scene.newEntity(gltfNodeName(asset, path, nodeIndex));
        const auto [position, rotation, scale] = gltfNodeLocalTransform(node);
        entity.emplace<TransformComponent>(position, rotation, scale);

        if (parent)
            parent->addChild(entity);
        if (node.meshIndex)
            entity.emplace<MeshComponent>(AssetHandle<Mesh>{.id = meshes.at(*node.meshIndex)});

        for (std::size_t childIndex : node.children)
            self(childIndex, entity);
        return entity;
    };

    for (std::size_t nodeIndex : source.nodeIndices)
        createEntity(nodeIndex, std::nullopt).updateTransformHierarchy();
}

Scene GltfImporter::commit(AssetRegistry& destination) &&
{
    destination.adopt(std::move(m_assets));
    return std::move(m_scene);
}

}
