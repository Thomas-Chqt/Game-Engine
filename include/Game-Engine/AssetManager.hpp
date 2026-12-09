#pragma once

#include "Game-Engine/AssetTypes.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/ThreadPool.hpp"
#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/AssetLease.hpp"

#include <cstddef>
#include <memory>

namespace GE
{

class AssetContainerCache;

class AssetManager
{
public:
    AssetManager() = delete;
    AssetManager(const AssetManager&) = delete;
    AssetManager(AssetManager&&) = default;

    AssetManager(gfx::Device*, const AssetRegistry*, AssetContainerCache*, ThreadPool*);

    template<Asset T>
    std::shared_ptr<AssetLease<T>> acquire(AssetID);

    ~AssetManager();

private:
    gfx::Device* m_device;
    const AssetRegistry* m_registry;
    AssetContainerCache* m_containers;
    ThreadPool* m_threads;

    std::unordered_map<AssetID, std::weak_ptr<AssetLeaseBase>> m_loads;

public:
    AssetManager& operator=(const AssetManager&) = delete;
    AssetManager& operator=(AssetManager&&) = default;
};

}
