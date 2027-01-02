#include "Game-Engine/GltfImporter.hpp"
#include "AssetContainerCache.hpp"
#include "Game-Engine/Mesh.hpp"
#include "Game-Engine/Scene.hpp"
#include "GltfAssetContainer.hpp"
#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/AssetSource.hpp"

#include <Graphics/Enums.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <ranges>
#include <unordered_map>
#include <vector>
#include <utility>

namespace GE
{

namespace
{

AssetID registerMaterial(
    AssetRegistry& registry, const std::filesystem::path& containerPath, std::map<std::pair<std::size_t, gfx::PixelFormat>, AssetID>& registeredTextures,
    const fastgltf::Asset& gltfAsset, std::size_t materialIdx)
{
    auto texture = [&](std::size_t idx, gfx::PixelFormat pixelFormat) -> AssetID {
        const auto key = std::make_pair(idx, pixelFormat);
        auto it = registeredTextures.find(key);
        if (it == registeredTextures.end()) {
            const auto& texture = gltfAsset.textures.at(idx);
            auto name = texture.name.empty()
                ? std::format("{}#texture{}", containerPath.stem().string(), idx)
                : std::string(texture.name);
            auto [insertedIt, inserted] = registeredTextures.emplace(
                key, registry.registerAsset(std::move(name), GltfTextureSource{
                    .path = containerPath, .index = idx, .pixelFormat = pixelFormat
                })
            );
            assert(inserted);
            (void)inserted;
            it = insertedIt;
        }
        return it->second;
    };

    const fastgltf::Material& gltfMaterial = gltfAsset.materials.at(materialIdx);
    MaterialSource geMaterial{};

    geMaterial.baseColor = glm::vec4{
        gltfMaterial.pbrData.baseColorFactor.x(),
        gltfMaterial.pbrData.baseColorFactor.y(),
        gltfMaterial.pbrData.baseColorFactor.z(),
        gltfMaterial.pbrData.baseColorFactor.w()
    };
    geMaterial.baseColorTexture = gltfMaterial.pbrData.baseColorTexture.transform([&](const fastgltf::TextureInfo& info){
        return texture(info.textureIndex, gfx::PixelFormat::RGBA8_sRGB);
    }).value_or(BUILT_IN_WHITE_TEXTURE_ID);
    geMaterial.metallic = gltfMaterial.pbrData.metallicFactor;
    geMaterial.roughness = gltfMaterial.pbrData.roughnessFactor;
    geMaterial.metallicRoughnessTexture = gltfMaterial.pbrData.metallicRoughnessTexture.transform([&](const fastgltf::TextureInfo& info){
        return texture(info.textureIndex, gfx::PixelFormat::RGBA8_unorm);
    }).value_or(BUILT_IN_WHITE_TEXTURE_ID);
    geMaterial.normalTexture = gltfMaterial.normalTexture.transform([&](const fastgltf::NormalTextureInfo& info){
        return texture(info.textureIndex, gfx::PixelFormat::RGBA8_unorm);
    }).value_or(BUILT_IN_NORMAL_TEXTURE_ID);
    geMaterial.emissiveColor = glm::vec3{
        gltfMaterial.emissiveFactor.x(),
        gltfMaterial.emissiveFactor.y(),
        gltfMaterial.emissiveFactor.z()
    };
    geMaterial.emissiveTexture = gltfMaterial.emissiveTexture.transform([&](const fastgltf::TextureInfo& info){
        return texture(info.textureIndex, gfx::PixelFormat::RGBA8_sRGB);
    }).value_or(BUILT_IN_WHITE_TEXTURE_ID);

    auto name = gltfMaterial.name.empty()
        ? std::format("{}#material{}", containerPath.stem().string(), materialIdx)
        : std::string(gltfMaterial.name);
    return registry.registerAsset(std::move(name), geMaterial);
}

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

}

GltfImporter::GltfImporter(AssetContainerCache& assetContainers, const std::filesystem::path& path)
    : m_scene(path.stem().string())
{
    const auto container = assetContainers.acquire<GltfAssetContainer>(path);
    const fastgltf::Asset& gltfAsset = container->asset();
    std::map<std::pair<std::size_t, gfx::PixelFormat>, AssetID> registeredTextures;
    std::unordered_map<std::size_t, AssetID> registeredMaterials;

    auto material = [&](std::size_t idx) -> AssetID {
        auto it = registeredMaterials.find(idx);
        if (it == registeredMaterials.end()) {
            auto [insertedIt, inserted] = registeredMaterials.insert({
                idx, registerMaterial(m_assets, path, registeredTextures, gltfAsset, idx)
            });
            assert(inserted);
            (void)inserted;
            it = insertedIt;
        }
        return it->second;
    };

    std::unordered_map<std::size_t, AssetID> registeredMeshes;
    for (const fastgltf::Node& node : gltfAsset.nodes)
    {
        if (!node.meshIndex || registeredMeshes.contains(*node.meshIndex))
            continue;

        const std::size_t meshIndex = *node.meshIndex;
        const fastgltf::Mesh& mesh = gltfAsset.meshes.at(meshIndex);
        auto primitiveMaterials = mesh.primitives | std::views::transform([&](const fastgltf::Primitive& primitive) -> AssetID {
            return primitive.materialIndex ? material(*primitive.materialIndex) : BUILT_IN_DEFAULT_MATERIAL_ID;
        });
        auto name = mesh.name.empty()
            ? std::format("{}#mesh{}", path.stem().string(), meshIndex)
            : std::string(mesh.name);
        registeredMeshes.emplace(meshIndex, m_assets.registerAsset(std::move(name), GltfMeshSource{
            .path = path,
            .index = meshIndex,
            .primitiveMaterials = primitiveMaterials | std::ranges::to<std::vector>()
        }));
    }

    // GCC 14.3 and 15.2 crash on this lambda with an explicit object parameter (this auto&& self).
    auto createEntity = [&](auto& self, std::size_t nodeIndex, std::optional<GE::Entity> parent) -> GE::Entity
    {
        const fastgltf::Node& node = gltfAsset.nodes.at(nodeIndex);
        GE::Entity entity = m_scene.newEntity(gltfNodeName(gltfAsset, path, nodeIndex));
        const auto [position, rotation, scale] = gltfNodeLocalTransform(node);
        entity.emplace<GE::TransformComponent>(position, rotation, scale);

        if (parent.has_value())
            parent->addChild(entity);

        if (node.meshIndex)
            entity.emplace<MeshComponent>(AssetHandle<Mesh>(registeredMeshes.at(*node.meshIndex)));

        for (std::size_t childNodeIndex : node.children)
            self(self, childNodeIndex, entity);

        return entity;
    };

    if (gltfAsset.scenes.empty())
        return;

    const fastgltf::Scene& gltfScene = gltfAsset.defaultScene
        ? gltfAsset.scenes.at(*gltfAsset.defaultScene)
        : gltfAsset.scenes.front();
    if (!gltfScene.name.empty())
        m_scene.setName(std::string(gltfScene.name));
    for (std::size_t nodeIndex : gltfScene.nodeIndices)
        createEntity(createEntity, nodeIndex, std::nullopt).updateTransformHierarchy();
}

std::pair<AssetRegistry, Scene> GltfImporter::extract() &&
{
    return std::make_pair(std::move(m_assets), std::move(m_scene));
}

}
