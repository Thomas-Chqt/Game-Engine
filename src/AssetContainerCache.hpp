#pragma once

#include "AssetContainerBase.hpp"

#include <concepts>
#include <memory>
#include <filesystem>
#include <unordered_map>

namespace GE
{

class AssetContainerCache
{
public:
    AssetContainerCache() = default;
    AssetContainerCache(const AssetContainerCache&) = delete;
    AssetContainerCache(AssetContainerCache&&) = delete;

    template<std::derived_from<AssetContainerBase> AssetContainer>
    std::shared_ptr<const AssetContainer> acquire(const std::filesystem::path&);

    ~AssetContainerCache() = default;

private:
    std::unordered_map<std::filesystem::path, std::weak_ptr<AssetContainerBase>> m_containers;

public:
    AssetContainerCache& operator = (const AssetContainerCache&) = delete;
    AssetContainerCache& operator = (AssetContainerCache&&) = delete;
};

template<std::derived_from<AssetContainerBase> AssetContainer>
std::shared_ptr<const AssetContainer> AssetContainerCache::acquire(const std::filesystem::path& path)
{
    auto& entry = m_containers[path];
    if (auto existing = std::dynamic_pointer_cast<AssetContainer>(entry.lock()))
        return existing;

    auto container = std::make_shared<AssetContainer>(path);
    entry = container;
    return container;
}

}
