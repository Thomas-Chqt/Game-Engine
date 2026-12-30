#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetRecord.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "Game-Engine/Material.hpp"
#include "Game-Engine/Mesh.hpp"
#include "AssetRecordImpl.hpp"
#include "MaterialLoader.hpp"
#include "MeshLoader.hpp"
#include "TextureLoader.hpp"

#include <Graphics/Enums.hpp>
#include <Graphics/Texture.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <cassert>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

namespace GE
{

AssetRegistry::AssetRegistry()
{
    registerAsset(BUILT_IN_WHITE_TEXTURE_ID, "built_in_white_texture", FlatColorTextureSource{
        .color = glm::vec4(1.0f),
        .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    registerAsset(BUILT_IN_NORMAL_TEXTURE_ID, "built_in_normal_texture", FlatColorTextureSource{
        .color = glm::vec4(0.5f, 0.5f, 1.0f, 1.0f),
        .pixelFormat = gfx::PixelFormat::RGBA8_unorm
    });
    registerAsset(BUILT_IN_DEFAULT_MATERIAL_ID, "built_in_default_material", MaterialSource{
        .baseColor = glm::vec4(1.0f),
        .baseColorTexture = BUILT_IN_WHITE_TEXTURE_ID,
        .metallic = 0.0f,
        .roughness = 1.0f,
        .metallicRoughnessTexture = BUILT_IN_WHITE_TEXTURE_ID,
        .normalTexture = BUILT_IN_NORMAL_TEXTURE_ID,
        .emissiveColor = glm::vec3(0.0f),
        .emissiveTexture = BUILT_IN_WHITE_TEXTURE_ID
    });
    insertRecord(BUILT_IN_CUBE_ID, std::make_unique<AssetRecordImpl<Mesh, BuiltInMeshLoader>>(
        "built_in_cube", BuiltInMeshId::cube
    ));
}

AssetID AssetRegistry::registerAsset(std::string name, AssetSource source)
{
    const AssetID id = uuids::uuid_system_generator{}();
    registerAsset(id, std::move(name), std::move(source));
    return id;
}

void AssetRegistry::registerAsset(AssetID id, std::string name, AssetSource source)
{
    auto record = std::visit([&]<typename Source>(Source& data) -> std::unique_ptr<AssetRecordBase> {
        if constexpr (std::is_same_v<Source, GltfMeshSource>) {
            return std::make_unique<AssetRecordImpl<Mesh, GltfMeshLoader>>(
                std::move(name), std::move(data.path), data.index, std::move(data.primitiveMaterials));
        }
        else if constexpr (std::is_same_v<Source, MaterialSource>) {
            return std::make_unique<AssetRecordImpl<Material, MaterialLoader>>(std::move(name), std::move(data));
        }
        else if constexpr (std::is_same_v<Source, FileTextureSource>) {
            return std::make_unique<AssetRecordImpl<gfx::Texture, FileTextureLoader>>(
                std::move(name), std::move(data.path), data.pixelFormat);
        }
        else if constexpr (std::is_same_v<Source, GltfTextureSource>) {
            return std::make_unique<AssetRecordImpl<gfx::Texture, GltfTextureLoader>>(
                std::move(name), std::move(data.path), data.index, data.pixelFormat);
        }
        else {
            static_assert(std::is_same_v<Source, FlatColorTextureSource>);
            return std::make_unique<AssetRecordImpl<gfx::Texture, FlatColorTextureLoader>>(
                std::move(name), data.color, data.pixelFormat);
        }
    }, source);
    insertRecord(id, std::move(record));
}

void AssetRegistry::insertRecord(AssetID id, std::unique_ptr<AssetRecordBase> record)
{
    assert(record);
    [[maybe_unused]] const auto [it, inserted] = m_records.emplace(id, std::move(record));
    assert(inserted);
}

const AssetRecordBase& AssetRegistry::get(AssetID id) const
{
    const auto it = m_records.find(id);
    assert(it != m_records.end());
    return *it->second;
}

void AssetRegistry::insert(AssetRegistry&& other)
{
    assert(this != &other);
    m_records.merge(other.m_records);
    assert(other.m_records.size() == 4);
}

}
