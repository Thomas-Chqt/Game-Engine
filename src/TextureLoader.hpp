#pragma once

#include "AssetLoader.hpp"
#include "AssetContainerCache.hpp"

#include <Graphics/Texture.hpp>
#include <Graphics/Device.hpp>
#include <Graphics/CommandBuffer.hpp>
#include <Graphics/Enums.hpp>

#include <glm/glm.hpp>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <utility>

namespace GE
{

class FileTextureLoader : public AssetLoader<gfx::Texture>
{
public:
    FileTextureLoader() = delete;
    FileTextureLoader(FileTextureLoader&&) = delete;
    FileTextureLoader(const FileTextureLoader&) = delete;

    FileTextureLoader(std::filesystem::path, gfx::PixelFormat);

    const std::filesystem::path& path() const;
    gfx::PixelFormat pixelFormat() const;

    std::size_t dependencyCount() const override { return 0; }
    AssetID dependency(std::size_t) const override { std::unreachable(); }

    std::shared_ptr<gfx::Texture> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>&
    ) const override;

    ~FileTextureLoader() override = default;

private:
    std::filesystem::path m_containerPath;
    gfx::PixelFormat m_pixelFormat;

public:
    FileTextureLoader& operator = (FileTextureLoader&&) = delete;
    FileTextureLoader& operator = (const FileTextureLoader&) = delete;
};


class GltfTextureLoader : public AssetLoader<gfx::Texture>
{
public:
    GltfTextureLoader() = delete;
    GltfTextureLoader(GltfTextureLoader&&) = delete;
    GltfTextureLoader(const GltfTextureLoader&) = delete;

    GltfTextureLoader(std::filesystem::path, std::size_t idx, gfx::PixelFormat);

    const std::filesystem::path& path() const;
    std::size_t index() const;
    gfx::PixelFormat pixelFormat() const;

    std::size_t dependencyCount() const override { return 0; }
    AssetID dependency(std::size_t) const override { std::unreachable(); }

    std::shared_ptr<gfx::Texture> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>&
    ) const override;

    ~GltfTextureLoader() override = default;

private:
    std::filesystem::path m_containerPath;
    std::size_t m_idx;
    gfx::PixelFormat m_pixelFormat;

public:
    GltfTextureLoader& operator = (GltfTextureLoader&&) = delete;
    GltfTextureLoader& operator = (const GltfTextureLoader&) = delete;
};


class FlatColorTextureLoader : public AssetLoader<gfx::Texture>
{
public:
    FlatColorTextureLoader() = delete;
    FlatColorTextureLoader(const FlatColorTextureLoader&) = delete;
    FlatColorTextureLoader(FlatColorTextureLoader&&) = delete;

    FlatColorTextureLoader(glm::vec4 color, gfx::PixelFormat);

    const glm::vec4& color() const;
    gfx::PixelFormat pixelFormat() const;

    std::size_t dependencyCount() const override { return 0; }
    AssetID dependency(std::size_t) const override { std::unreachable(); }

    std::shared_ptr<gfx::Texture> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>&
    ) const override;

    ~FlatColorTextureLoader() override = default;

private:
    glm::vec4 m_color;
    gfx::PixelFormat m_pixelFormat;

public:
    FlatColorTextureLoader& operator = (const FlatColorTextureLoader&) = delete;
    FlatColorTextureLoader& operator = (FlatColorTextureLoader&&) = delete;
};

}
