#include "MaterialLoader.hpp"

#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "Game-Engine/Material.hpp"

#include <Graphics/Texture.hpp>

#include <array>
#include <cassert>
#include <memory>
#include <ranges>

namespace GE
{

namespace
{

constexpr auto textureMembers = std::array{
    &MaterialSource::baseColorTexture,
    &MaterialSource::metallicRoughnessTexture,
    &MaterialSource::normalTexture,
    &MaterialSource::emissiveTexture
};

}

MaterialLoader::MaterialLoader(MaterialSource source)
    : m_sourceData(source)
{
}

const MaterialSource& MaterialLoader::sourceData() const
{
    return m_sourceData;
}

std::size_t MaterialLoader::dependencyCount() const
{
    return textureMembers.size();
}

AssetID MaterialLoader::dependency(std::size_t index) const
{
    assert(index < textureMembers.size());
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-constant-array-index, cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    return m_sourceData.*textureMembers[index];
}

std::shared_ptr<Material> MaterialLoader::load(
    AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
    const std::map<AssetID, AssetHandleBase>& dependencies
) const
{
    const auto texture = [&](AssetID id) {
        const auto it = dependencies.find(id);
        assert(it != dependencies.end());
        return AssetHandle<gfx::Texture>(it->second);
    };
    auto material = std::make_shared<Material>(Material{
        .baseColor = m_sourceData.baseColor,
        .baseColorTexture = texture(m_sourceData.baseColorTexture),
        .metallic = m_sourceData.metallic,
        .roughness = m_sourceData.roughness,
        .metallicRoughnessTexture = texture(m_sourceData.metallicRoughnessTexture),
        .normalTexture = texture(m_sourceData.normalTexture),
        .emissiveColor = m_sourceData.emissiveColor,
        .emissiveTexture = texture(m_sourceData.emissiveTexture)
    });

    for (const auto& dependency : dependencies | std::views::values)
        dependency.completion().get();

    return material;
}

}
