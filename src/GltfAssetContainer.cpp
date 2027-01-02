#include "GltfAssetContainer.hpp"
#include "AssetContainerBase.hpp"
#include "fastgltf/core.hpp"

#include <tracy/Tracy.hpp>

#include <fastgltf/types.hpp>

#include <format>
#include <stdexcept>
#include <utility>
#include <variant>

namespace GE
{

GltfAssetContainer::GltfAssetContainer(std::filesystem::path path)
    : AssetContainerBase(std::move(path))
{
    ZoneScopedN("GltfAssetContainer::GltfAssetContainer");

    fastgltf::Expected<fastgltf::GltfDataBuffer> gltfDataBuffer = fastgltf::GltfDataBuffer::FromPath(AssetContainerBase::path());
    if (gltfDataBuffer.error() != fastgltf::Error::None)
        throw std::runtime_error(std::format("{}: failed to load glTF: data error", AssetContainerBase::path().string()));
    m_data = std::move(gltfDataBuffer.get());

    fastgltf::Parser parser;
    fastgltf::Expected<fastgltf::Asset> asset = parser.loadGltf(
        m_data,
        AssetContainerBase::path().parent_path(),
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
        throw std::runtime_error(std::format("{}: failed to load glTF: {}", AssetContainerBase::path().string(), fastgltf::getErrorName(asset.error())));

    const auto& parsed = asset.get();
    for (const auto& buffer : parsed.buffers) {
        const bool hasDeclaredBytes = std::visit([&](const auto& source) {
            if constexpr (requires { source.bytes.size(); })
                return source.bytes.size() >= buffer.byteLength;
            return false;
        }, buffer.data);
        if (!hasDeclaredBytes)
            throw std::runtime_error(std::format("{}: failed to load glTF: buffer data is missing or truncated", AssetContainerBase::path().string()));
    }
    for (const auto& view : parsed.bufferViews) {
        if (view.bufferIndex >= parsed.buffers.size())
            throw std::runtime_error(std::format("{}: failed to load glTF: buffer view references a missing buffer", AssetContainerBase::path().string()));
        const auto bufferLength = parsed.buffers.at(view.bufferIndex).byteLength;
        if (view.byteOffset > bufferLength || view.byteLength > bufferLength - view.byteOffset)
            throw std::runtime_error(std::format("{}: failed to load glTF: buffer view exceeds its buffer", AssetContainerBase::path().string()));
    }

    m_asset = std::move(asset.get());
}

}
