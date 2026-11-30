#pragma once

#include "Game-Engine/AssetTypes.hpp"
#include "Game-Engine/AssetLoader.hpp"

#include <string_view>

namespace GE
{

class AssetRecordBase
{
public:
    virtual AssetType type() const = 0;
    virtual std::string_view typeName() const = 0;

    virtual ~AssetRecordBase() = default;
};

template<Asset T>
class AssetRecord : AssetRecordBase
{
public:
    AssetType type() const override;
    std::string_view typeName() const override;

    virtual const AssetLoader<T>& loader() const = 0;

    ~AssetRecord() override = default;
};

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
class AssetRecordImpl final : AssetRecord<T>
{
public:
    const AssetLoader<T>& loader() const override;

    ~AssetRecordImpl() override = default;

private:
    AssetLoaderT m_loader;
};

template<Asset T>
AssetType AssetRecord<T>::type() const
{
    return AssetTraits<T>::type;
}

template<Asset T>
std::string_view AssetRecord<T>::typeName() const
{
    return AssetTraits<T>::name;
}

}
