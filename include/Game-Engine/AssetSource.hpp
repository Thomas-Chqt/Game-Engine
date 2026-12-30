#ifndef ASSETSOURCE_HPP
#define ASSETSOURCE_HPP

#include "Game-Engine/AssetID.hpp"

#include <Graphics/Enums.hpp>
#include <glm/glm.hpp>

#include <cstddef>
#include <filesystem>
#include <variant>
#include <vector>

namespace GE
{

struct GltfMeshSource
{
    std::filesystem::path path;
    std::size_t index;
    std::vector<AssetID> primitiveMaterials;
};

struct MaterialSource
{
    glm::vec4 baseColor;
    AssetID baseColorTexture;

    float metallic;
    float roughness;
    AssetID metallicRoughnessTexture;

    AssetID normalTexture;

    glm::vec3 emissiveColor;
    AssetID emissiveTexture;
};

struct GltfTextureSource
{
    std::filesystem::path path;
    std::size_t index;
    gfx::PixelFormat pixelFormat;
};

struct FileTextureSource
{
    std::filesystem::path path;
    gfx::PixelFormat pixelFormat;
};

struct FlatColorTextureSource
{
    glm::vec4 color;
    gfx::PixelFormat pixelFormat;
};

using AssetSource = std::variant<
    GltfMeshSource,
    MaterialSource,
    GltfTextureSource,
    FileTextureSource,
    FlatColorTextureSource
>;

}

#endif // ASSETSOURCE_HPP
