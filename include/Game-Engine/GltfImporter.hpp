#pragma once

#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/Scene.hpp"

#include <filesystem>
#include <utility>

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

    std::pair<AssetRegistry, Scene> extract() &&;

    // TODO : extract only the user select entities
    // template<std::ranges::range T>
    // requires std::convertible_to<std::ranges::range_reference_t<T>, EntityID>
    // std::pair<AssetRegistry, Scene> extract(T ids) &&;

private:
    AssetRegistry m_assets;
    Scene m_scene;
};

}
