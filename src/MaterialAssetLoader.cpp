#include "Game-Engine/MaterialAssetLoader.hpp"
#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/AssetContainer.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cassert>
#include <type_traits>

namespace GE
{

AssetLoader<Material>::AssetLoader(gfx::Device* device, AssetManager* manager, const AssetLocation<Material>& location)
    : AssetLoaderBase<Material>(device, manager), m_source(location)
{
}

AssetLoader<Material>::AssetLoader(gfx::Device* device, AssetManager* manager, BuiltInMaterial material)
    : AssetLoaderBase<Material>(device, manager), m_source(material)
{
}

std::shared_ptr<Material> AssetLoader<Material>::load(std::span<const AssetHandle> dependencies) const
{
    assert(m_assetManager);
    return std::visit([&](const auto& source) -> std::shared_ptr<Material> {
        using Source = std::decay_t<decltype(source)>;
        if constexpr (std::is_same_v<Source, BuiltInMaterial>) {
            return std::make_shared<Material>(Material{
                .baseColor = glm::vec4(1.0f),
                .baseColorTexture = assetDependency(dependencies, BUILT_IN_WHITE_TEXTURE_ID),
                .metallic = 0.0f,
                .roughness = 1.0f,
                .metallicRoughnessTexture = assetDependency(dependencies, BUILT_IN_WHITE_TEXTURE_ID),
                .normalTexture = assetDependency(dependencies, BUILT_IN_NORMAL_TEXTURE_ID),
                .normalScale = 1.0f,
                .emissiveColor = glm::vec3(0.0f),
                .emissiveTexture = assetDependency(dependencies, BUILT_IN_WHITE_TEXTURE_ID)
            });
        }
        else {
            auto container = m_assetManager->assetContainer(source.containerPath);
            auto* gltf = dynamic_cast<GltfAssetContainer*>(container.get());
            assert(gltf);
            const auto& material = gltf->asset().materials.at(source.index);
            auto texture = [&](const auto& info, AssetID fallback, gfx::PixelFormat format = gfx::PixelFormat::RGBA8_sRGB) -> const AssetHandle& {
                const AssetID id = info ? m_assetManager->assetId(VAssetLocation(AssetLocation<gfx::Texture>{source.containerPath, info->textureIndex, format})) : fallback;
                return assetDependency(dependencies, id);
            };
            return std::make_shared<Material>(Material{
                .baseColor = glm::vec4(glm::make_vec3(material.pbrData.baseColorFactor.data()),
                    material.alphaMode == fastgltf::AlphaMode::Opaque ? 1.0f : material.pbrData.baseColorFactor.w()),
                .baseColorTexture = texture(material.pbrData.baseColorTexture, BUILT_IN_WHITE_TEXTURE_ID),
                .metallic = material.pbrData.metallicFactor,
                .roughness = material.pbrData.roughnessFactor,
                .metallicRoughnessTexture = texture(material.pbrData.metallicRoughnessTexture, BUILT_IN_WHITE_TEXTURE_ID, gfx::PixelFormat::RGBA8_unorm),
                .normalTexture = texture(material.normalTexture, BUILT_IN_NORMAL_TEXTURE_ID, gfx::PixelFormat::RGBA8_unorm),
                .normalScale = material.normalTexture ? material.normalTexture->scale : 1.0f,
                .emissiveColor = glm::make_vec3(material.emissiveFactor.data()),
                .emissiveTexture = texture(material.emissiveTexture, BUILT_IN_WHITE_TEXTURE_ID)
            });
        }
    }, m_source);
}

}
