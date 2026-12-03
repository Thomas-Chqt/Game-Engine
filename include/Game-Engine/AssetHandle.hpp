#pragma once

#include "Game-Engine/AssetID.hpp"

#include <future>
#include <memory>

namespace GE
{

class AssetManager;

template<typename T> class AssetLoadState;

template<typename T>
class AssetLease
{
public:
    AssetLease() = default;

    explicit operator bool() const { return m_state != nullptr; }
    std::shared_future<void> completion() const;

    // Read the resource after successful completion.
    std::shared_ptr<T> get() const;

private:
    friend class AssetManager;
    explicit AssetLease(std::shared_ptr<AssetLoadState<T>> state);

    std::shared_ptr<AssetLoadState<T>> m_state;
};

template<typename T>
struct AssetHandle
{
    AssetID id;
    AssetLease<T> lease;
};

}
