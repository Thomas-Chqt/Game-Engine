#pragma once

#include "Game-Engine/Material.hpp"
#include "Game-Engine/Mesh.hpp"
#include "Game-Engine/TypeList.hpp"

#include <Graphics/Texture.hpp>

#include <string_view>

namespace GE
{

using AssetTypes = TypeList<Mesh, Material, gfx::Texture>;

enum AssetType :uint8_t { mesh, material, texture };

template<typename T>
concept Asset = IsTypeInList<T, AssetTypes>;

template<Asset T>
struct AssetTraits;

template<>
struct AssetTraits<Mesh>
{
    static constexpr std::string_view name = "Mesh";
    static constexpr AssetType type = AssetType::mesh;
};

template<>
struct AssetTraits<Material>
{
    static constexpr std::string_view name = "Material";
    static constexpr AssetType type = AssetType::material;
};

template<>
struct AssetTraits<gfx::Texture>
{
    static constexpr std::string_view name = "Texture";
    static constexpr AssetType type = AssetType::texture;
};

}
