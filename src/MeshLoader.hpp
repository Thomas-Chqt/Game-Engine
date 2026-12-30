#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/Mesh.hpp"
#include "AssetLoader.hpp"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <vector>

namespace GE
{

class GltfMeshLoader : public AssetLoader<Mesh>
{
public:
    GltfMeshLoader() = delete;
    GltfMeshLoader(const GltfMeshLoader&) = delete;
    GltfMeshLoader(GltfMeshLoader&&) = delete;

    GltfMeshLoader(
        std::filesystem::path, std::size_t idx, std::vector<AssetID> primitiveMaterials
    );

    const std::filesystem::path& path() const;
    std::size_t index() const;

    std::size_t dependencyCount() const override;
    AssetID dependency(std::size_t index) const override;

    std::shared_ptr<Mesh> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>& dependencies
    ) const override;

    ~GltfMeshLoader() override = default;

private:
    std::filesystem::path m_containerPath;
    std::size_t m_idx;
    std::vector<AssetID> m_primitiveMaterials;

public:
    GltfMeshLoader& operator = (const GltfMeshLoader&) = delete;
    GltfMeshLoader& operator = (GltfMeshLoader&&) = delete;
};

class BuiltInMeshLoader : public AssetLoader<Mesh>
{
public:
    BuiltInMeshLoader() = delete;
    BuiltInMeshLoader(const BuiltInMeshLoader&) = delete;
    BuiltInMeshLoader(BuiltInMeshLoader&&) = delete;

    explicit BuiltInMeshLoader(BuiltInMeshId);

    std::size_t dependencyCount() const override;
    AssetID dependency(std::size_t index) const override;

    std::shared_ptr<Mesh> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>& dependencies
    ) const override;

    ~BuiltInMeshLoader() override = default;

private:
    BuiltInMeshId m_id;

public:
    BuiltInMeshLoader& operator=(const BuiltInMeshLoader&) = delete;
    BuiltInMeshLoader& operator=(BuiltInMeshLoader&&) = delete;
};

}
