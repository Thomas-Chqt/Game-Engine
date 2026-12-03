#pragma once

#include "Game-Engine/AssetHandle.hpp"
#include <glm/glm.hpp>

namespace gfx { class Texture; }

namespace GE
{

struct Material
{
    glm::vec4 baseColor;
    AssetHandle<gfx::Texture> baseColorTexture;

    float metallic;
    float roughness;
    AssetHandle<gfx::Texture> metallicRoughnessTexture;
    AssetHandle<gfx::Texture> normalTexture;
    float normalScale;

    glm::vec3 emissiveColor;
    AssetHandle<gfx::Texture> emissiveTexture;

    void visitAssetHandles(auto&& visit)
    {
        visit(baseColorTexture);
        visit(metallicRoughnessTexture);
        visit(normalTexture);
        visit(emissiveTexture);
    }
};

}
