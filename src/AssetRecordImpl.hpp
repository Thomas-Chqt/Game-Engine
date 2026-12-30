#pragma once

#include "Game-Engine/AssetTypes.hpp"
#include "AssetLoader.hpp"
#include "Game-Engine/AssetRecord.hpp"

#include <concepts>
#include <utility>

namespace GE
{

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
class AssetRecordImpl final : public AssetRecord<T>
{
public:
    AssetRecordImpl() = delete;
    AssetRecordImpl(const AssetRecordImpl&) = delete;
    AssetRecordImpl(AssetRecordImpl&&) = delete;

    template<typename ... Params>
    requires std::constructible_from<AssetLoaderT, Params&&...>
    AssetRecordImpl(std::string name, Params&&...params);

    std::size_t dependencyCount() const override;
    AssetID dependency(std::size_t index) const override;

    const AssetLoader<T>& loader() const override;

    ~AssetRecordImpl() override = default;

private:
    AssetLoaderT m_loader;

public:
    AssetRecordImpl& operator = (const AssetRecordImpl&) = delete;
    AssetRecordImpl& operator = (AssetRecordImpl&&) = delete;
};

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
template<typename... Params> requires std::constructible_from<AssetLoaderT, Params&&...>
AssetRecordImpl<T, AssetLoaderT>::AssetRecordImpl(std::string name, Params&&...params)
    : AssetRecord<T>(std::move(name))
    , m_loader(std::forward<Params>(params)...)
{
}

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
std::size_t AssetRecordImpl<T, AssetLoaderT>::dependencyCount() const
{
    return m_loader.dependencyCount();
}

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
AssetID AssetRecordImpl<T, AssetLoaderT>::dependency(std::size_t index) const
{
    return m_loader.dependency(index);
}

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
const AssetLoader<T>& AssetRecordImpl<T, AssetLoaderT>::loader() const
{
    return m_loader;
}

}
