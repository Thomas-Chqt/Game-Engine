#pragma once

#include "Game-Engine/AssetHandle.hpp"
#include <glm/glm.hpp>

namespace GE
{

struct Material
{
    glm::vec4 baseColor;
    AssetHandle baseColorTexture;

    float metallic;
    float roughness;
    AssetHandle metallicRoughnessTexture;
    AssetHandle normalTexture;
    float normalScale;

    glm::vec3 emissiveColor;
    AssetHandle emissiveTexture;

};

}
