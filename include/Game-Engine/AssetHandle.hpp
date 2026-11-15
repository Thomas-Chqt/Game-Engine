#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/Export.hpp"

#include <cassert>
#include <future>
#include <span>
#include <utility>

namespace GE
{

class AssetManager;

// The manager must outlive its leases. Copying retains; moving transfers ownership.
class GE_API AssetLease
{
public:
    AssetLease() = default;
    AssetLease(const AssetLease&);
    AssetLease(AssetLease&&) noexcept;

    explicit operator bool() const noexcept { return m_manager != nullptr; }
    std::shared_future<void> completion() const;

    ~AssetLease() noexcept;

    AssetLease& operator=(const AssetLease&);
    AssetLease& operator=(AssetLease&&) noexcept;

private:
    friend class AssetManager;
    AssetLease(AssetManager*, AssetID, std::shared_future<void>);

    AssetManager* m_manager = nullptr;
    AssetID m_id = 0;
    std::shared_future<void> m_completion;
};

struct AssetHandle
{
    AssetID id = 0;
    // Empty for stored definitions; an owning reference after AssetManager::load(id).
    AssetLease lease;
};

// Loaders retain their already acquired children through this view.
inline const AssetHandle& assetDependency(std::span<const AssetHandle> dependencies, AssetID id)
{
    for (const AssetHandle& dependency : dependencies) {
        if (dependency.id == id)
            return dependency;
    }
    assert(false && "asset is missing from its registered dependencies");
    std::unreachable();
}

}
