#include "TextureLoader.hpp"

#include "AssetContainerCache.hpp"
#include "GltfAssetContainer.hpp"
#include "ImageAssetContainer.hpp"
#include "Game-Engine/TypeList.hpp"

#include <Graphics/CommandBuffer.hpp>
#include <Graphics/Device.hpp>
#include <Graphics/Texture.hpp>
#include <Graphics/Enums.hpp>

#include <glm/glm.hpp>

#include <stb_image/stb_image.h>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <fastgltf/types.hpp>

#include <memory>
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <variant>

namespace GE
{

namespace
{

std::shared_ptr<gfx::Texture> load(const gfx::Device& device, gfx::CommandBuffer& commandBuffer, const std::byte* bytes, uint32_t width, uint32_t height, gfx::PixelFormat pixelFormat)
{
    ZoneScopedN("AssetLoader<gfx::Texture>::upload_bytes_to_gpu");

    assert(bytes);
    assert(pixelFormat == gfx::PixelFormat::RGBA8_sRGB || pixelFormat == gfx::PixelFormat::RGBA8_unorm);
    assert(width > 0);
    assert(height > 0);

    std::shared_ptr<gfx::Texture> texture = device.newTexture(gfx::Texture::Descriptor{
        .type = gfx::TextureType::texture2d,
        .width = width,
        .height = height,
        .mipLevelCount = static_cast<uint32_t>(std::floor(std::log2(std::max(width, height)))) + 1,
        .pixelFormat = pixelFormat,
        .usages = gfx::TextureUsage::copySource | gfx::TextureUsage::copyDestination | gfx::TextureUsage::shaderRead,
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    });
    assert(texture);

    std::shared_ptr<gfx::Buffer> stagingBuffer = device.newBuffer(gfx::Buffer::Descriptor{
        .size = static_cast<size_t>(width) * static_cast<size_t>(height) * pixelFormatSize(pixelFormat),
        .usages = gfx::BufferUsage::copySource,
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });
    assert(stagingBuffer);

    std::memcpy(stagingBuffer->content<uint32_t>(), bytes, stagingBuffer->size());

    auto blitPassDescritor = device.newBlitPassDescriptor();
    commandBuffer.beginBlitPass(*blitPassDescritor);
    commandBuffer.copyBufferToTexture(stagingBuffer, texture);
    if (texture->mipLevelCount() > 1)
        commandBuffer.generateMipmaps(texture);
    commandBuffer.endBlitPass();

    return texture;
}

std::shared_ptr<gfx::Texture> load(const gfx::Device& device, gfx::CommandBuffer& commandBuffer, std::span<const std::byte> encodedBytes, gfx::PixelFormat pixelFormat)
{
    using UniqueStbiUc = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;

    int width = 0;
    int height = 0;

    TracyCZoneN(tracyZoneCtx, "stbi_load_from_memory", true);
    UniqueStbiUc bytes = UniqueStbiUc(
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(encodedBytes.data()), static_cast<int>(encodedBytes.size()), &width, &height, nullptr, STBI_rgb_alpha),
        stbi_image_free);
    TracyCZoneEnd(tracyZoneCtx);

    if (!bytes)
        throw std::runtime_error("failed to load embedded texture");

    return load(device, commandBuffer, reinterpret_cast<const std::byte*>(bytes.get()), static_cast<uint32_t>(width), static_cast<uint32_t>(height), pixelFormat);
}

} // namespace

FileTextureLoader::FileTextureLoader(std::filesystem::path path, gfx::PixelFormat pixelFormat)
    : m_containerPath(std::move(path))
    , m_pixelFormat(pixelFormat)
{
}

const std::filesystem::path& FileTextureLoader::path() const
{
    return m_containerPath;
}

gfx::PixelFormat FileTextureLoader::pixelFormat() const
{
    return m_pixelFormat;
}

std::shared_ptr<gfx::Texture> FileTextureLoader::load(
    AssetContainerCache& containers, const gfx::Device& device, gfx::CommandBuffer& commandBuffer,
    const std::map<AssetID, AssetHandleBase>&
) const
{
    auto image = containers.acquire<ImageAssetContainer>(m_containerPath);
    return ::GE::load(device, commandBuffer, image->encodedBytes(), m_pixelFormat);
}

GltfTextureLoader::GltfTextureLoader(std::filesystem::path path, std::size_t index, gfx::PixelFormat pixelFormat)
    : m_containerPath(std::move(path))
    , m_idx(index)
    , m_pixelFormat(pixelFormat)
{
}

const std::filesystem::path& GltfTextureLoader::path() const
{
    return m_containerPath;
}

std::size_t GltfTextureLoader::index() const
{
    return m_idx;
}

gfx::PixelFormat GltfTextureLoader::pixelFormat() const
{
    return m_pixelFormat;
}

std::shared_ptr<gfx::Texture> GltfTextureLoader::load(
    AssetContainerCache& containers, const gfx::Device& device, gfx::CommandBuffer& commandBuffer,
    const std::map<AssetID, AssetHandleBase>& dependencies
) const
{
    ZoneScopedN("GltfTextureLoader::load");

    auto gltfContainer = containers.acquire<GltfAssetContainer>(m_containerPath);
    const fastgltf::Texture& texture = gltfContainer->asset().textures.at(m_idx);
    assert(texture.imageIndex.has_value());
    const fastgltf::Image& image = gltfContainer->asset().images.at(*texture.imageIndex);

    return std::visit([&]<typename T>(const T& source) -> std::shared_ptr<gfx::Texture> {
        if constexpr (std::same_as<T, fastgltf::sources::BufferView>) {
            const fastgltf::BufferView& bufferView = gltfContainer->asset().bufferViews.at(source.bufferViewIndex);
            const fastgltf::Buffer& buffer = gltfContainer->asset().buffers.at(bufferView.bufferIndex);
            const std::span<const std::byte> bufferBytes = std::visit([&]<typename Y>(const Y& bufferSource) -> std::span<const std::byte> {
                if constexpr (!IsTypeInList<Y, TypeList<std::monostate, fastgltf::sources::BufferView, fastgltf::sources::URI, fastgltf::sources::CustomBuffer, fastgltf::sources::Fallback>>)
                    return std::span<const std::byte>(bufferSource.bytes.data(), bufferSource.bytes.size());
                else
                    throw std::runtime_error("unsuported buffer data");
            }, buffer.data);
            return ::GE::load(device, commandBuffer, bufferBytes.subspan(bufferView.byteOffset, bufferView.byteLength), m_pixelFormat);
        }
        else if constexpr (std::same_as<T, fastgltf::sources::URI>) {
            assert(source.uri.isLocalPath());
            return FileTextureLoader(gltfContainer->path().parent_path() / source.uri.fspath(), m_pixelFormat).load(containers, device, commandBuffer, dependencies);
        }
        else if constexpr (!IsTypeInList<T, TypeList<std::monostate, fastgltf::sources::CustomBuffer, fastgltf::sources::Fallback>>)
            return ::GE::load(device, commandBuffer, std::span<const std::byte>(source.bytes.data(), source.bytes.size()), m_pixelFormat);
        else
            throw std::runtime_error("unsuported image data");
    }, image.data);
}

FlatColorTextureLoader::FlatColorTextureLoader(glm::vec4 color, gfx::PixelFormat pixelFormat)
    : m_color(color)
    , m_pixelFormat(pixelFormat)
{
}

const glm::vec4& FlatColorTextureLoader::color() const
{
    return m_color;
}

gfx::PixelFormat FlatColorTextureLoader::pixelFormat() const
{
    return m_pixelFormat;
}

std::shared_ptr<gfx::Texture> FlatColorTextureLoader::load(
    AssetContainerCache&, const gfx::Device& device, gfx::CommandBuffer& commandBuffer,
    const std::map<AssetID, AssetHandleBase>&
) const
{
    assert(m_color.r >= 0.0f && m_color.r <= 1.0f);
    assert(m_color.g >= 0.0f && m_color.g <= 1.0f);
    assert(m_color.b >= 0.0f && m_color.b <= 1.0f);
    assert(m_color.a >= 0.0f && m_color.a <= 1.0f);

    const std::array<std::byte, 4> pixel = {
        static_cast<std::byte>(static_cast<uint8_t>(m_color.r * 255.0f)),
        static_cast<std::byte>(static_cast<uint8_t>(m_color.g * 255.0f)),
        static_cast<std::byte>(static_cast<uint8_t>(m_color.b * 255.0f)),
        static_cast<std::byte>(static_cast<uint8_t>(m_color.a * 255.0f))
    };

    const std::array<std::byte, 16> pixels = {
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3]
    };

    return ::GE::load(device, commandBuffer, pixels.data(), 2, 2, m_pixelFormat);
}

} // namespace GE
