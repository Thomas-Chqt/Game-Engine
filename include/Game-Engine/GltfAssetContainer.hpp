#pragma once

#include "Game-Engine/AssetContainerBase.hpp"

#include <fastgltf/core.hpp>

#include <filesystem>

namespace GE
{

class GltfAssetContainer final : public AssetContainerBase
{
public:
    GltfAssetContainer() = delete;
    GltfAssetContainer(const GltfAssetContainer&) = delete;
    GltfAssetContainer(GltfAssetContainer&&) = delete;

    explicit GltfAssetContainer(std::filesystem::path);

    const std::filesystem::path& path() const { return m_path; }
    const fastgltf::Asset& asset() const { return m_asset; }

    ~GltfAssetContainer() override = default;

private:
    std::filesystem::path m_path;
    fastgltf::GltfDataBuffer m_data;
    fastgltf::Asset m_asset;

public:
    GltfAssetContainer& operator=(const GltfAssetContainer&) = delete;
    GltfAssetContainer& operator=(GltfAssetContainer&&) = delete;
};

}
