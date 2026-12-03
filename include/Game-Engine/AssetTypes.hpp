#pragma once

#include "Game-Engine/AssetDefinitions.hpp"
#include "Game-Engine/TypeList.hpp"

#include <Graphics/Texture.hpp>

#include <cstdint>
#include <string_view>

namespace GE
{

struct Mesh;
struct Material;

using AssetTypes = TypeList<Mesh, Material, gfx::Texture>;

enum class AssetType : uint8_t { mesh, material, texture };

template<typename T>
concept Asset = IsTypeInList<T, AssetTypes>;

template<Asset T>
struct AssetTraits;

template<>
struct AssetTraits<Mesh>
{
    using Definition = MeshDefinition;
    static constexpr std::string_view name = "Mesh";
    static constexpr AssetType type = AssetType::mesh;
};

template<>
struct AssetTraits<Material>
{
    using Definition = MaterialDefinition;
    static constexpr std::string_view name = "Material";
    static constexpr AssetType type = AssetType::material;
};

template<>
struct AssetTraits<gfx::Texture>
{
    using Definition = TextureDefinition;
    static constexpr std::string_view name = "Texture";
    static constexpr AssetType type = AssetType::texture;
};

}
