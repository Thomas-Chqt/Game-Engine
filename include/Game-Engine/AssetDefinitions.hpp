#pragma once

#include "Game-Engine/AssetID.hpp"

#include <Graphics/Enums.hpp>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <variant>
#include <vector>

namespace GE
{

enum class BuiltInMesh { cube };

struct GltfMeshSource
{
    std::filesystem::path path;
    std::size_t meshIndex;
    std::vector<AssetID> primitiveMaterials;
};

using MeshDefinition = std::variant<GltfMeshSource, BuiltInMesh>;

struct MaterialDefinition
{
    glm::vec4 baseColor{1.0f};
    AssetID baseColorTexture = BUILT_IN_WHITE_TEXTURE_ID;
    float metallic = 0.0f;
    float roughness = 1.0f;
    AssetID metallicRoughnessTexture = BUILT_IN_WHITE_TEXTURE_ID;
    AssetID normalTexture = BUILT_IN_NORMAL_TEXTURE_ID;
    float normalScale = 1.0f;
    glm::vec3 emissiveColor{0.0f};
    AssetID emissiveTexture = BUILT_IN_WHITE_TEXTURE_ID;
};

struct GltfTextureSource
{
    std::filesystem::path path;
    std::size_t textureIndex;
};

struct EncodedTextureSource
{
    std::vector<std::byte> bytes;
};

struct RawTextureSource
{
    std::vector<std::byte> bytes;
    uint32_t width;
    uint32_t height;
};

struct TextureDefinition
{
    // The path alternative is a standalone image. A color describes a solid texture.
    std::variant<std::filesystem::path, GltfTextureSource, EncodedTextureSource, RawTextureSource, glm::vec4> source;
    gfx::PixelFormat pixelFormat = gfx::PixelFormat::RGBA8_sRGB;
};

}
