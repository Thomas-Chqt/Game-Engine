#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/Export.hpp"

#include <cassert>
#include <future>
#include <utility>

namespace GE
{

class AssetManager;

// The manager must outlive its leases. Copying retains; moving transfers ownership.
class GE_API AssetLease
{
public:
    AssetLease() = default;
    AssetLease(AssetManager*, AssetID);
    AssetLease(const AssetLease&);
    AssetLease(AssetLease&&) noexcept;

    explicit operator bool() const noexcept { return m_manager != nullptr; }
    std::shared_future<void> completion() const;

    ~AssetLease() noexcept;

    AssetLease& operator=(const AssetLease&);
    AssetLease& operator=(AssetLease&&) noexcept;

private:
    AssetManager* m_manager = nullptr;
    AssetID m_id = 0;
    std::shared_future<void> m_completion;
};

struct AssetHandle
{
    AssetID id = 0;
    // Empty for stored definitions; an owning reference after acquiring an AssetLease.
    AssetLease lease;
};

}
