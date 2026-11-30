#pragma once

#include "Game-Engine/AssetContainerBase.hpp"

#include <cassert>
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
    std::shared_ptr<AssetContainer> acquire(const std::filesystem::path&);

    ~AssetContainerCache() = default;

private:
    std::unordered_map<std::filesystem::path, std::weak_ptr<AssetContainerBase>> m_containers;

public:
    AssetContainerCache& operator = (const AssetContainerCache&) = delete;
    AssetContainerCache& operator = (AssetContainerCache&&) = delete;
};

template<std::derived_from<AssetContainerBase> AssetContainer>
std::shared_ptr<AssetContainer> AssetContainerCache::acquire(const std::filesystem::path& path)
{
    auto it = m_containers.find(path);
    if (it == m_containers.end()) {
        std::shared_ptr<AssetContainer> newContainer = std::make_shared<AssetContainer>(path);
        [[maybe_unused]] auto [newIt, inserted] = m_containers.insert(newContainer);
        assert(inserted);
        return newContainer;
    }
    if (auto lockedShared = it->second.lock()) {
        assert(typeid(lockedShared.get()) == typeid(AssetContainer));
        std::shared_ptr<AssetContainer> container = std::static_pointer_cast<AssetContainer>(lockedShared);
        return container;
    }
    std::shared_ptr<AssetContainer> newContainer = std::make_shared<AssetContainer>(path);
    it->second = newContainer;
    return newContainer;
}

}
