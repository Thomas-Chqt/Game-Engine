#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetManager.hpp"

#include <cassert>
#include <concepts>
#include <cstdint>
#include <future>

namespace GE
{

class AssetHandleBase
{
public:
    AssetHandleBase() = delete;
    AssetHandleBase(const AssetHandleBase&);
    AssetHandleBase(AssetHandleBase&&) noexcept;

    explicit AssetHandleBase(AssetID);
    AssetHandleBase(AssetID, AssetManager&);

    AssetID id() const;
    const std::shared_future<void>& completion() const;
    bool isValid() const;
    bool isReady() const;

    ~AssetHandleBase();

protected:
    AssetManager* m_assetManager = nullptr;

private:
    AssetID m_id;
    std::shared_future<void> m_completion;

public:
    AssetHandleBase& operator = (const AssetHandleBase&);
    AssetHandleBase& operator = (AssetHandleBase&&) noexcept;
};

template<Asset T>
class AssetHandle : public AssetHandleBase
{
public:
    AssetHandle();
    using AssetHandleBase::AssetHandleBase;

    explicit AssetHandle(const AssetHandleBase& base)
        : AssetHandleBase(base)
    {
    }

    const T& ressource() const;
    uint32_t bindlessHandle() const requires std::same_as<T, gfx::Texture>;
};

template<> AssetHandle<Mesh>::AssetHandle();
template<> AssetHandle<Material>::AssetHandle();
template<> AssetHandle<gfx::Texture>::AssetHandle();

template<Asset T>
const T& AssetHandle<T>::ressource() const
{
    assert(isReady());
    completion().get();
    return *m_assetManager->getRessource<T>(id());
}

template<Asset T>
uint32_t AssetHandle<T>::bindlessHandle() const requires std::same_as<T, gfx::Texture>
{
    assert(isReady());
    completion().get();
    return m_assetManager->getBindlessHandle(id());
}

}
