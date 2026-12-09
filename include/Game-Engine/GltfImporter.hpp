#pragma once

#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/Scene.hpp"

#include <filesystem>
#include <memory>

namespace GE
{

class AssetContainerCache;
class GltfAssetContainer;

class GltfImporter
{
public:
    GltfImporter(AssetContainerCache&, const std::filesystem::path&);

    const AssetRegistry& assets() const { return m_assets; }
    const Scene& scene() const { return m_scene; }

private:
    std::shared_ptr<const GltfAssetContainer> m_container;
    AssetRegistry m_assets;
    Scene m_scene;
};

}
