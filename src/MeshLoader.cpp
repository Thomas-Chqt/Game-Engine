#include "MeshLoader.hpp"
#include "AssetLoader.hpp"
#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/Material.hpp"
#include "GltfAssetContainer.hpp"
#include "AssetContainerCache.hpp"
#include "Game-Engine/Mesh.hpp"

#include <Graphics/CommandBuffer.hpp>
#include <Graphics/Device.hpp>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
#endif
#include <fastgltf/core.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <tracy/Tracy.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <ranges>
#include <utility>
#include <stdexcept>

namespace gltf = fastgltf;

namespace GE
{

namespace
{

constexpr auto cubeVertices = std::to_array<Vertex>({
    { .pos={-1, -1, -1}, .uv={0, 1}, .normal={-1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={-1,  1, -1}, .uv={1, 1}, .normal={-1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={-1,  1,  1}, .uv={1, 0}, .normal={-1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={-1, -1,  1}, .uv={0, 0}, .normal={-1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={-1, -1,  1}, .uv={0, 1}, .normal={ 0,  0,  1}, .tangent={ 0,  1,  1, 1} },
    { .pos={-1,  1,  1}, .uv={1, 1}, .normal={ 0,  0,  1}, .tangent={ 0,  1,  1, 1} },
    { .pos={ 1,  1,  1}, .uv={1, 0}, .normal={ 0,  0,  1}, .tangent={ 0,  1,  1, 1} },
    { .pos={ 1, -1,  1}, .uv={0, 0}, .normal={ 0,  0,  1}, .tangent={ 0,  1,  1, 1} },
    { .pos={ 1, -1,  1}, .uv={0, 1}, .normal={ 1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={ 1,  1,  1}, .uv={1, 1}, .normal={ 1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={ 1,  1, -1}, .uv={1, 0}, .normal={ 1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={ 1, -1, -1}, .uv={0, 0}, .normal={ 1,  0,  0}, .tangent={ 0,  1,  0, 1} },
    { .pos={ 1, -1, -1}, .uv={1, 0}, .normal={ 0,  0, -1}, .tangent={ 0, -1, -1, 1} },
    { .pos={ 1,  1, -1}, .uv={0, 0}, .normal={ 0,  0, -1}, .tangent={ 0, -1, -1, 1} },
    { .pos={-1,  1, -1}, .uv={0, 1}, .normal={ 0,  0, -1}, .tangent={ 0, -1, -1, 1} },
    { .pos={-1, -1, -1}, .uv={1, 1}, .normal={ 0,  0, -1}, .tangent={ 0, -1, -1, 1} },
    { .pos={-1, -1,  1}, .uv={0, 1}, .normal={ 0, -1,  0}, .tangent={ 1,  0,  0, 1} },
    { .pos={ 1, -1,  1}, .uv={1, 1}, .normal={ 0, -1,  0}, .tangent={ 1,  0,  0, 1} },
    { .pos={ 1, -1, -1}, .uv={1, 0}, .normal={ 0, -1,  0}, .tangent={ 1,  0,  0, 1} },
    { .pos={-1, -1, -1}, .uv={0, 0}, .normal={ 0, -1,  0}, .tangent={ 1,  0,  0, 1} },
    { .pos={ 1,  1,  1}, .uv={0, 1}, .normal={ 0,  1,  0}, .tangent={-1,  0,  0, 1} },
    { .pos={-1,  1,  1}, .uv={1, 1}, .normal={ 0,  1,  0}, .tangent={-1,  0,  0, 1} },
    { .pos={-1,  1, -1}, .uv={1, 0}, .normal={ 0,  1,  0}, .tangent={-1,  0,  0, 1} },
    { .pos={ 1,  1, -1}, .uv={0, 0}, .normal={ 0,  1,  0}, .tangent={-1,  0,  0, 1} },
});

constexpr auto cubeIndices = std::to_array<uint32_t>({
     2,  1,  0,  3,  2,  0,
     6,  5,  4,  7,  6,  4,
    10,  9,  8, 11, 10,  8,
    14, 13, 12, 15, 14, 12,
    18, 17, 16, 19, 18, 16,
    22, 21, 20, 23, 22, 20
});

std::shared_ptr<gfx::Buffer> newDeviceLocalBuffer(const gfx::Device& device, gfx::CommandBuffer& commandBuffer, gfx::BufferUsage usage, const std::ranges::sized_range auto& data)
{
    using Element = std::ranges::range_value_t<decltype(data)>;
    const auto size = sizeof(Element) * std::ranges::size(data);
    std::shared_ptr<gfx::Buffer> buffer = device.newBuffer({
        .size = size,
        .usages = usage | gfx::BufferUsage::copyDestination,
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    });
    std::shared_ptr<gfx::Buffer> staging = device.newBuffer({
        .size = size,
        .usages = gfx::BufferUsage::copySource,
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });
    std::ranges::copy(data, staging->content<Element>());
    commandBuffer.copyBufferToBuffer(staging, buffer, size);
    return buffer;
}

} // namespace

GltfMeshLoader::GltfMeshLoader(
    std::filesystem::path path, std::size_t idx, std::vector<AssetID> primitiveMaterials
)
    : m_containerPath(std::move(path))
    , m_idx(idx)
    , m_primitiveMaterials(std::move(primitiveMaterials))
{
}

const std::filesystem::path& GltfMeshLoader::path() const
{
    return m_containerPath;
}

std::size_t GltfMeshLoader::index() const
{
    return m_idx;
}

std::size_t GltfMeshLoader::dependencyCount() const
{
    return m_primitiveMaterials.size();
}

AssetID GltfMeshLoader::dependency(std::size_t index) const
{
    assert(index < m_primitiveMaterials.size());
    return m_primitiveMaterials[index];
}

std::shared_ptr<Mesh> GltfMeshLoader::load(
    AssetContainerCache& containers, const gfx::Device& device, gfx::CommandBuffer& commandBuffer,
    const std::map<AssetID, AssetHandleBase>& dependencies
) const
{
    ZoneScopedN("MeshLoader::load");

    auto gltfContainer = containers.acquire<GltfAssetContainer>(m_containerPath);
    const gltf::Asset& asset = gltfContainer->asset();
    const gltf::Mesh& gltfMesh = asset.meshes.at(m_idx);
    if (m_primitiveMaterials.size() != gltfMesh.primitives.size())
        throw std::runtime_error(std::format("{}: failed to load glTF: primitive material count doesnt match primitive count", m_containerPath.string()));

    auto mesh = std::make_shared<Mesh>();
    auto blitPassDescriptor = device.newBlitPassDescriptor();
    commandBuffer.beginBlitPass(*blitPassDescriptor);
    for (uint32_t i = 0; const gltf::Primitive& primitive : gltfMesh.primitives)
    {
        if (primitive.type != gltf::PrimitiveType::Triangles)
            throw std::runtime_error(std::format("{}: failed to load glTF: unsuported primitive type", m_containerPath.string()));

        auto findAccessor = [&](std::string_view name) -> const gltf::Accessor* {
            auto it = primitive.findAttribute(name);
            return it == primitive.attributes.end() ? nullptr : &asset.accessors[it->accessorIndex];
        };

        const gltf::Accessor* posAccessor = findAccessor("POSITION");
        if (posAccessor == nullptr)
            throw std::runtime_error(std::format("{}: failed to load glTF: pos accessor not found", m_containerPath.string()));

        const gltf::Accessor* indicesAccessor = primitive.indicesAccessor.has_value() ? &asset.accessors[*primitive.indicesAccessor] : nullptr;
        if (indicesAccessor == nullptr)
            throw std::runtime_error(std::format("{}: failed to load glTF: index accessor not found", m_containerPath.string()));

        const gltf::Accessor* uvAccessor = findAccessor("TEXCOORD_0");
        const gltf::Accessor* normalAccessor = findAccessor("NORMAL");
        const gltf::Accessor* tangentAccessor = findAccessor("TANGENT");

        auto vertices = std::views::iota(std::size_t(0), posAccessor->count) | std::views::transform([&](std::size_t i) -> Vertex {
            return Vertex{
                .pos = gltf::getAccessorElement<glm::vec3>(asset, *posAccessor, i),
                .uv = uvAccessor ? uvAccessor->count > i ? gltf::getAccessorElement<glm::vec2>(asset, *uvAccessor, i) : glm::vec2{} : glm::vec2{},
                .normal = normalAccessor ? normalAccessor->count > i ? gltf::getAccessorElement<glm::vec3>(asset, *normalAccessor, i) : glm::vec3{} : glm::vec3{},
                .tangent = tangentAccessor ? tangentAccessor->count > i ? gltf::getAccessorElement<glm::vec4>(asset, *tangentAccessor, i) : glm::vec4{} : glm::vec4{}
            };
        });
        auto indices = std::views::iota(std::size_t(0), indicesAccessor->count) | std::views::transform([&](std::size_t i) -> uint32_t {
            return gltf::getAccessorElement<uint32_t>(asset, *indicesAccessor, i);
        });
        AssetID materialAssetId = m_primitiveMaterials.at(i);

        mesh->subMeshes.emplace_back(SubMesh{
            .name = std::format("{}{}", gltfMesh.name, i),
            .vertexBuffer = newDeviceLocalBuffer(device, commandBuffer, gfx::BufferUsage::vertexBuffer, vertices),
            .indexBuffer = newDeviceLocalBuffer(device, commandBuffer, gfx::BufferUsage::indexBuffer, indices),
            .material = AssetHandle<Material>(dependencies.at(materialAssetId)),
        });

        ++i;
    }
    commandBuffer.endBlitPass();

    for (const auto& dependency : dependencies | std::views::values)
        dependency.completion().get();

    return mesh;
}

BuiltInMeshLoader::BuiltInMeshLoader(BuiltInMeshId id)
    : m_id(id)
{
}

std::size_t BuiltInMeshLoader::dependencyCount() const
{
    return 1;
}

AssetID BuiltInMeshLoader::dependency([[maybe_unused]] std::size_t index) const
{
    assert(index == 0);
    return BUILT_IN_DEFAULT_MATERIAL_ID;
}

std::shared_ptr<Mesh> BuiltInMeshLoader::load(
    AssetContainerCache&, const gfx::Device& device, gfx::CommandBuffer& commandBuffer,
    const std::map<AssetID, AssetHandleBase>& dependencies
) const
{
    ZoneScopedN("BuiltInMeshLoader::load");

    switch (m_id)
    {
    case BuiltInMeshId::cube:
        auto blitPassDescriptor = device.newBlitPassDescriptor();
        commandBuffer.beginBlitPass(*blitPassDescriptor);
        auto mesh = std::make_unique<Mesh>(Mesh{
            .subMeshes = std::vector<SubMesh>{{
                .name = "built_in_cube_submesh",
                .vertexBuffer = newDeviceLocalBuffer(device, commandBuffer, gfx::BufferUsage::vertexBuffer, cubeVertices),
                .indexBuffer = newDeviceLocalBuffer(device, commandBuffer, gfx::BufferUsage::indexBuffer, cubeIndices),
                .material = AssetHandle<Material>(dependencies.at(BUILT_IN_DEFAULT_MATERIAL_ID))
            }}
        });
        commandBuffer.endBlitPass();
        dependencies.at(BUILT_IN_DEFAULT_MATERIAL_ID).completion().get();
        return mesh;
    }

    std::unreachable();
}

} // namespace GE
