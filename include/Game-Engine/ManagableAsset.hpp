/*
 * ---------------------------------------------------
 * ManagableAsset.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/08/14 13:06:07
 * ---------------------------------------------------
 */

#ifndef MANAGABLEASSET_HPP
#define MANAGABLEASSET_HPP

#include "Game-Engine/TypeList.hpp"
#include "Game-Engine/Mesh.hpp"
#include "Game-Engine/Material.hpp"

#include <Graphics/Texture.hpp>

namespace GE
{

using ManagableAssetTypes = TypeList<Mesh, Material, gfx::Texture>;

template<typename T>
concept ManagableAsset = IsTypeInList<T, ManagableAssetTypes>;

template<ManagableAsset T> struct ManagableAssetTraits;
template<> struct ManagableAssetTraits<Material> { static constexpr std::string_view name = "Material"; };
template<> struct ManagableAssetTraits<Mesh>         { static constexpr std::string_view name = "Mesh";    };
template<> struct ManagableAssetTraits<gfx::Texture> { static constexpr std::string_view name = "Texture"; };

} // namespace GE

#endif // MANAGABLEASSET_HPP
