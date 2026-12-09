#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetLoader.hpp"
#include "Game-Engine/Mesh.hpp"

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

    GltfMeshLoader(std::filesystem::path, size_t idx, std::vector<AssetID> primitiveMaterials);

    std::shared_ptr<Mesh> load(AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&) const override;

    ~GltfMeshLoader() override = default;

private:
    std::filesystem::path m_containerPath;
    size_t m_idx;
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

    BuiltInMeshLoader(BuiltInMeshId);

    std::shared_ptr<Mesh> load(AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&) const override;

    ~BuiltInMeshLoader() override = default;

private:
    BuiltInMeshId m_id;

public:
    BuiltInMeshLoader& operator=(const BuiltInMeshLoader&) = delete;
    BuiltInMeshLoader& operator=(BuiltInMeshLoader&&) = delete;
};

}
