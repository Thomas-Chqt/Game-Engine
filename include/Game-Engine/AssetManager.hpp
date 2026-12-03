#pragma once

#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <cstddef>
#include <memory>
#include <unordered_map>

namespace gfx { class Device; }

namespace GE
{

class AssetContainerCache;
class AssetRegistry;
class ThreadPool;
class AssetLoadStateBase;

class AssetManager
{
public:
    AssetManager(const AssetRegistry&, gfx::Device&, ThreadPool&, AssetContainerCache&);
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;
    ~AssetManager();

    template<Asset T> AssetLease<T> acquire(AssetID);

    std::size_t leaseCount(AssetID) const;
    bool isLoaded(AssetID) const;

private:
    // Start the asset's loader and acquire its declared dependencies.
    void startLoad(AssetID, const std::shared_ptr<AssetLoadStateBase>&);
    // Attach leases to its runtime handles before publishing the result.
    void finalizeLoad(const std::shared_ptr<AssetLoadStateBase>&);

    const AssetRegistry& m_registry;
    gfx::Device& m_device;
    ThreadPool& m_threads;
    AssetContainerCache& m_containers;

    std::unordered_map<AssetID, std::weak_ptr<AssetLoadStateBase>> m_loads;
};

}
