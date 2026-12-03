/*
 * ---------------------------------------------------
 * TextureAssetLoader.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "Game-Engine/TextureAssetLoader.hpp"

#include "Game-Engine/AssetContainerCache.hpp"
#include "Game-Engine/GltfAssetContainer.hpp"
#include "Game-Engine/ImageAssetContainer.hpp"
#include "Game-Engine/TypeList.hpp"
#include "fastgltf/types.hpp"

#include <Graphics/CommandBuffer.hpp>
#include <Graphics/Device.hpp>
#include <Graphics/Texture.hpp>

#include <glm/glm.hpp>

#include <stb_image/stb_image.h>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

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
#include <type_traits>
#include <utility>
#include <variant>
#include <source_location>

namespace GE
{

namespace
{

struct TextureUpload
{
    AssetLoadContext& context;
    gfx::PixelFormat pixelFormat;

    std::shared_ptr<gfx::Texture> load(const GltfTextureSource&);
    std::shared_ptr<gfx::Texture> load(const std::filesystem::path&);
    std::shared_ptr<gfx::Texture> load(const EncodedTextureSource& source) { return load(std::span(source.bytes)); }
    std::shared_ptr<gfx::Texture> load(const RawTextureSource& source) { return load(source.bytes.data(), source.width, source.height); }
    std::shared_ptr<gfx::Texture> load(std::span<const std::byte>);
    std::shared_ptr<gfx::Texture> load(const glm::vec4&);
    std::shared_ptr<gfx::Texture> load(const std::byte*, uint32_t width, uint32_t height);
};

std::shared_ptr<gfx::Texture> TextureUpload::load(const GltfTextureSource& location)
{
    ZoneScopedN(std::source_location::current().function_name());

    auto gltfContainer = context.containers.acquire<GltfAssetContainer>(location.path);
    const fastgltf::Texture& texture = gltfContainer->asset().textures.at(location.textureIndex);
    assert(texture.imageIndex.has_value());
    const fastgltf::Image& image = gltfContainer->asset().images.at(*texture.imageIndex);

    auto imageSource = std::visit([&]<typename T>(const T& source) -> std::variant<std::filesystem::path, std::span<const std::byte>> {
        if constexpr (std::same_as<T, fastgltf::sources::BufferView>) {
            const fastgltf::BufferView& bufferView = gltfContainer->asset().bufferViews.at(source.bufferViewIndex);
            const fastgltf::Buffer& buffer = gltfContainer->asset().buffers.at(bufferView.bufferIndex);
            const std::span<const std::byte> bufferBytes = std::visit([&]<typename Y>(const Y& bufferSource) -> std::span<const std::byte> {
                if constexpr (!IsTypeInList<Y, TypeList<std::monostate, fastgltf::sources::BufferView, fastgltf::sources::URI, fastgltf::sources::CustomBuffer, fastgltf::sources::Fallback>>)
                    return std::span<const std::byte>(bufferSource.bytes.data(), bufferSource.bytes.size());
                else
                    throw std::runtime_error("unsuported buffer data");
            }, buffer.data);
            return bufferBytes.subspan(bufferView.byteOffset, bufferView.byteLength);
        }
        else if constexpr (std::same_as<T, fastgltf::sources::URI>) {
            assert(source.uri.isLocalPath());
            return gltfContainer->path().parent_path() / source.uri.fspath();
        }
        else if constexpr (!IsTypeInList<T, TypeList<std::monostate, fastgltf::sources::CustomBuffer, fastgltf::sources::Fallback>>)
            return std::span<const std::byte>(source.bytes.data(), source.bytes.size());
        else
            throw std::runtime_error("unsuported image data");
    }, image.data);

    return std::visit([&](const auto& source) -> std::shared_ptr<gfx::Texture> { return load(source); }, imageSource);
}

std::shared_ptr<gfx::Texture> TextureUpload::load(const std::filesystem::path& path)
{
    auto image = context.containers.acquire<ImageAssetContainer>(path);
    return load(image->encodedBytes());
}

std::shared_ptr<gfx::Texture> TextureUpload::load(std::span<const std::byte> encodedBytes)
{
    using UniqueStbiUc = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;

    int width = 0;
    int height = 0;

    TracyCZoneN(tracyZoneCtx, "stbi_load_from_memory", true);
    UniqueStbiUc bytes = UniqueStbiUc(
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(encodedBytes.data()), static_cast<int>(encodedBytes.size()), &width, &height, nullptr, STBI_rgb_alpha), // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        stbi_image_free);
    TracyCZoneEnd(tracyZoneCtx);

    if (!bytes)
        throw std::runtime_error("failed to load embedded texture");

    return load(reinterpret_cast<const std::byte*>(bytes.get()), static_cast<uint32_t>(width), static_cast<uint32_t>(height)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
}

std::shared_ptr<gfx::Texture> TextureUpload::load(const glm::vec4& color)
{
    assert(color.r >= 0.0f && color.r <= 1.0f);
    assert(color.g >= 0.0f && color.g <= 1.0f);
    assert(color.b >= 0.0f && color.b <= 1.0f);
    assert(color.a >= 0.0f && color.a <= 1.0f);

    const auto toByte = [](float value) {
        return static_cast<std::byte>(static_cast<uint8_t>(value * 255.0f));
    };
    const std::array<std::byte, 4> pixel = {
        toByte(color.r),
        toByte(color.g),
        toByte(color.b),
        toByte(color.a)
    };
    const std::array<std::byte, 16> pixels = {
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3],
        pixel[0], pixel[1], pixel[2], pixel[3]
    };
    return load(pixels.data(), 2, 2);
}

std::shared_ptr<gfx::Texture> TextureUpload::load(const std::byte* bytes, uint32_t width, uint32_t height)
{
    ZoneScopedN("AssetLoader<gfx::Texture>::upload_bytes_to_gpu");

    assert(bytes);
    assert(pixelFormat == gfx::PixelFormat::RGBA8_sRGB || pixelFormat == gfx::PixelFormat::RGBA8_unorm);
    assert(width > 0);
    assert(height > 0);

    std::shared_ptr<gfx::Texture> texture = context.device.newTexture(gfx::Texture::Descriptor{
        .type = gfx::TextureType::texture2d,
        .width = width,
        .height = height,
        .mipLevelCount = static_cast<uint32_t>(std::floor(std::log2(std::max(width, height)))) + 1,
        .pixelFormat = pixelFormat,
        .usages = gfx::TextureUsage::copySource | gfx::TextureUsage::copyDestination | gfx::TextureUsage::shaderRead,
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    });
    assert(texture);

    std::shared_ptr<gfx::Buffer> stagingBuffer = context.device.newBuffer(gfx::Buffer::Descriptor{
        .size = static_cast<size_t>(width) * static_cast<size_t>(height) * pixelFormatSize(pixelFormat),
        .usages = gfx::BufferUsage::copySource,
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });
    assert(stagingBuffer);

    std::memcpy(stagingBuffer->content<uint32_t>(), bytes, stagingBuffer->size());

    auto& commandBuffer = context.uploads;
    auto blitPassDescritor = context.device.newBlitPassDescriptor();
    commandBuffer.beginBlitPass(*blitPassDescritor);
    commandBuffer.copyBufferToTexture(stagingBuffer, texture);
    if (texture->mipLevelCount() > 1)
        commandBuffer.generateMipmaps(texture);
    commandBuffer.endBlitPass();

    return texture;
}

} // namespace

template<>
std::shared_ptr<gfx::Texture> AssetLoader<gfx::Texture>::load(const TextureDefinition& texture, AssetLoadContext& context)
{
    TextureUpload upload{context, texture.pixelFormat};
    return std::visit([&](const auto& source) { return upload.load(source); }, texture.source);
}

} // namespace GE
