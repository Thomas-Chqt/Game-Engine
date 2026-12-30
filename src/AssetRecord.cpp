#include "Game-Engine/AssetRecord.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "Game-Engine/AssetTypes.hpp"
#include "Game-Engine/Material.hpp"
#include "Game-Engine/Mesh.hpp"

#include "MaterialLoader.hpp"
#include "MeshLoader.hpp"
#include "TextureLoader.hpp"

#include <Graphics/Texture.hpp>

#include <optional>
#include <ranges>
#include <vector>

namespace GE
{

namespace
{

template<class Loader, Asset T>
const Loader* getLoader(const AssetRecordBase& record)
{
    const auto* typed = dynamic_cast<const AssetRecord<T>*>(&record);
    return typed ? dynamic_cast<const Loader*>(&typed->loader()) : nullptr;
}

}

AssetRecordBase::AssetRecordBase(std::string name)
    : m_name(std::move(name))
{
}

const std::string& AssetRecordBase::assetName() const
{
    return m_name;
}

std::optional<AssetSource> AssetRecordBase::source() const
{
    if (const auto* mesh = getLoader<GltfMeshLoader, Mesh>(*this))
        return GltfMeshSource{
            .path = mesh->path(),
            .index = mesh->index(),
            .primitiveMaterials = dependencies() | std::ranges::to<std::vector>()
        };
    if (const auto* material = getLoader<MaterialLoader, Material>(*this))
        return material->sourceData();
    if (const auto* texture = getLoader<FileTextureLoader, gfx::Texture>(*this))
        return FileTextureSource{
            .path = texture->path(),
            .pixelFormat = texture->pixelFormat()
        };
    if (const auto* texture = getLoader<GltfTextureLoader, gfx::Texture>(*this))
        return GltfTextureSource{
            .path = texture->path(),
            .index = texture->index(),
            .pixelFormat = texture->pixelFormat()
        };
    if (const auto* texture = getLoader<FlatColorTextureLoader, gfx::Texture>(*this))
        return FlatColorTextureSource{
            .color = texture->color(),
            .pixelFormat = texture->pixelFormat()
        };
    return std::nullopt;
}

template class AssetRecord<Mesh>;
template class AssetRecord<Material>;
template class AssetRecord<gfx::Texture>;

}
