#include "Game-Engine/MaterialAssetLoader.hpp"
#include "Game-Engine/Material.hpp"

namespace GE
{

template<>
std::shared_ptr<Material> AssetLoader<Material>::load(const MaterialDefinition& material, AssetLoadContext&)
{
    return std::make_shared<Material>(Material{
        .baseColor = material.baseColor,
        .baseColorTexture = {.id = material.baseColorTexture},
        .metallic = material.metallic,
        .roughness = material.roughness,
        .metallicRoughnessTexture = {.id = material.metallicRoughnessTexture},
        .normalTexture = {.id = material.normalTexture},
        .normalScale = material.normalScale,
        .emissiveColor = material.emissiveColor,
        .emissiveTexture = {.id = material.emissiveTexture}
    });
}

}
