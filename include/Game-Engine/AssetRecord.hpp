#pragma once

#include "Game-Engine/AssetLoader.hpp"
#include "Game-Engine/AssetTypes.hpp"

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
class AssetRecord : public AssetRecordBase
{
public:
    AssetType type() const override;
    std::string_view typeName() const override;

    const AssetLoader<T>& loader() const = 0;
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
