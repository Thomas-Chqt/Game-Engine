/*
 * ---------------------------------------------------
 * MeshAssetLoader.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "Game-Engine/MeshAssetLoader.hpp"

#include "Game-Engine/AssetContainerCache.hpp"
#include "Game-Engine/GltfAssetContainer.hpp"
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
#include <format>
#include <memory>
#include <ranges>
#include <string_view>
#include <utility>
#include <source_location>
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

std::shared_ptr<gfx::Buffer> newDeviceLocalBuffer(gfx::Device& device, gfx::CommandBuffer& uploads,
    gfx::BufferUsage usage, const std::ranges::sized_range auto& data)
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
    uploads.copyBufferToBuffer(staging, buffer, size);
    return buffer;
}

std::shared_ptr<Mesh> loadMesh(const GltfMeshSource& source, AssetLoadContext& context)
{
    ZoneScopedN(std::source_location::current().function_name());

    auto container = context.containers.acquire<GltfAssetContainer>(source.path);
    const gltf::Asset& asset = container->asset();
    const gltf::Mesh& gltfMesh = asset.meshes.at(source.meshIndex);
    if (source.primitiveMaterials.size() != gltfMesh.primitives.size())
        throw std::runtime_error("glTF primitive count changed since the mesh was imported");

    auto& commandBuffer = context.uploads;
    auto mesh = std::make_shared<Mesh>();
    auto blitPassDescriptor = context.device.newBlitPassDescriptor();
    commandBuffer.beginBlitPass(*blitPassDescriptor);
    for (uint32_t i = 0; const gltf::Primitive& primitive : gltfMesh.primitives)
    {
        if (primitive.type != gltf::PrimitiveType::Triangles)
            throw std::runtime_error(std::format("{}: failed to load glTF: unsuported primitive type", source.path.string()));

        auto findAccessor = [&](std::string_view name) -> const gltf::Accessor* {
            auto it = std::ranges::find_if(primitive.attributes, [&](const gltf::Attribute& attribute) -> bool { return attribute.name == name; });
            return it == primitive.attributes.end() ? nullptr : &asset.accessors[it->accessorIndex];
        };

        const gltf::Accessor* posAccessor = findAccessor("POSITION");
        if (posAccessor == nullptr)
            throw std::runtime_error(std::format("{}: failed to load glTF: pos accessor not found", source.path.string()));

        const gltf::Accessor* indicesAccessor = primitive.indicesAccessor.has_value() ? &asset.accessors[*primitive.indicesAccessor] : nullptr;
        if (indicesAccessor == nullptr)
            throw std::runtime_error(std::format("{}: failed to load glTF: index accessor not found", source.path.string()));

        const gltf::Accessor* uvAccessor = findAccessor("TEXCOORD_0");
        const gltf::Accessor* normalAccessor = findAccessor("NORMAL");
        const gltf::Accessor* tangentAccessor = findAccessor("TANGENT");

        mesh->subMeshes.emplace_back(SubMesh{
            .name = std::format("{}{}", gltfMesh.name, i),
            .vertexBuffer = newDeviceLocalBuffer(context.device, commandBuffer, gfx::BufferUsage::vertexBuffer, std::views::iota(std::size_t(0), posAccessor->count) | std::views::transform([&](std::size_t i) -> Vertex {
                return Vertex{
                    .pos = gltf::getAccessorElement<glm::vec3>(asset, *posAccessor, i),
                    .uv = uvAccessor ? uvAccessor->count > i ? gltf::getAccessorElement<glm::vec2>(asset, *uvAccessor, i) : glm::vec2{} : glm::vec2{},
                    .normal = normalAccessor ? normalAccessor->count > i ? gltf::getAccessorElement<glm::vec3>(asset, *normalAccessor, i) : glm::vec3{} : glm::vec3{},
                    .tangent = tangentAccessor ? tangentAccessor->count > i ? gltf::getAccessorElement<glm::vec4>(asset, *tangentAccessor, i) : glm::vec4{} : glm::vec4{}
                };
            })),
            .indexBuffer = newDeviceLocalBuffer(context.device, commandBuffer, gfx::BufferUsage::indexBuffer, std::views::iota(std::size_t(0), indicesAccessor->count) | std::views::transform([&](std::size_t i) -> uint32_t {
                return gltf::getAccessorElement<uint32_t>(asset, *indicesAccessor, i);
            })),
            .material = {.id = source.primitiveMaterials[i]},
        });
        ++i;
    }
    commandBuffer.endBlitPass();

    return mesh;
}

std::shared_ptr<Mesh> loadMesh(BuiltInMesh builtInMesh, AssetLoadContext& context)
{
    ZoneScopedN(std::source_location::current().function_name());

    switch (builtInMesh)
    {
    case BuiltInMesh::cube:
        auto& commandBuffer = context.uploads;
        auto blitPassDescriptor = context.device.newBlitPassDescriptor();
        commandBuffer.beginBlitPass(*blitPassDescriptor);
        auto mesh = std::make_shared<Mesh>(Mesh{
            .subMeshes = std::vector<SubMesh>{{
                .name = "built_in_cube_submesh",
                .vertexBuffer = newDeviceLocalBuffer(context.device, commandBuffer, gfx::BufferUsage::vertexBuffer, cubeVertices),
                .indexBuffer = newDeviceLocalBuffer(context.device, commandBuffer, gfx::BufferUsage::indexBuffer, cubeIndices),
                .material = {.id = BUILT_IN_DEFAULT_MATERIAL_ID}
            }}
        });
        commandBuffer.endBlitPass();
        return mesh;
    }

    std::unreachable();
}

} // namespace

template<>
std::shared_ptr<Mesh> AssetLoader<Mesh>::load(const MeshDefinition& mesh, AssetLoadContext& context)
{
    return std::visit([&](const auto& source) { return loadMesh(source, context); }, mesh);
}

} // namespace GE
