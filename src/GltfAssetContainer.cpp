#include "Game-Engine/GltfAssetContainer.hpp"

#include <tracy/Tracy.hpp>

#include <fastgltf/types.hpp>

#include <stdexcept>
#include <utility>

namespace GE
{

GltfAssetContainer::GltfAssetContainer(std::filesystem::path path)
    : m_path(std::move(path))
{
    ZoneScopedN("GltfAssetContainer::GltfAssetContainer");

    fastgltf::Expected<fastgltf::GltfDataBuffer> gltfDataBuffer = fastgltf::GltfDataBuffer::FromPath(m_path);
    if (gltfDataBuffer.error() != fastgltf::Error::None)
        throw std::runtime_error(m_path.string() + ": failed to load glTF: data error");
    m_data = std::move(gltfDataBuffer.get());

    fastgltf::Parser parser;
    fastgltf::Expected<fastgltf::Asset> asset = parser.loadGltf(
        m_data,
        m_path.parent_path(),
        fastgltf::Options::LoadExternalBuffers | fastgltf::Options::GenerateMeshIndices,
        fastgltf::Category::Asset
        | fastgltf::Category::Buffers
        | fastgltf::Category::BufferViews
        | fastgltf::Category::Accessors
        | fastgltf::Category::Images
        | fastgltf::Category::Textures
        | fastgltf::Category::Materials
        | fastgltf::Category::Meshes
        | fastgltf::Category::Nodes
        | fastgltf::Category::Scenes
    );
    if (asset.error() != fastgltf::Error::None)
        throw std::runtime_error(m_path.string() + ": failed to load glTF: asset error");
    m_asset = std::move(asset.get());
}

}
