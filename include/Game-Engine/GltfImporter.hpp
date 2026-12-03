#pragma once

#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/Scene.hpp"

#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace GE
{

class GltfAssetContainer;

class GltfImporter
{
public:
    // Parses the source and stages a scene and fresh asset records for inspection.
    explicit GltfImporter(const std::filesystem::path&);

    const Scene& scene() const { return m_scene; }
    const AssetRegistry& assets() const { return m_assets; }
    std::span<const AssetID> meshes() const { return m_meshes; }

    // The destination supplies records for any reserved built-in IDs.
    Scene commit(AssetRegistry& destination) &&;

private:
    // Register textures first, then editable materials, then meshes. Resolve
    // file indices to the newly allocated IDs while building each definition.
    void stageAssets();
    void stageScene();

    std::shared_ptr<const GltfAssetContainer> m_container;
    AssetRegistry m_assets;
    Scene m_scene;
    std::vector<AssetID> m_meshes; // Indexed by glTF mesh index.
};

}
