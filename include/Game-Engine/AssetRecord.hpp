#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <utility>

namespace GE
{

template<Asset T>
class AssetLoader;

class AssetRecordBase
{
public:
    AssetRecordBase(std::string name);

    virtual AssetType type() const = 0;
    virtual std::string_view typeName() const = 0;

    virtual std::size_t dependencyCount() const = 0;
    virtual AssetID dependency(std::size_t index) const = 0;

    auto dependencies() const
    {
        return std::views::iota(std::size_t{0}, dependencyCount()) | std::views::transform([this](std::size_t index) {
            return dependency(index);
        });
    }

    const std::string& assetName() const;
    std::optional<AssetSource> source() const;

    virtual ~AssetRecordBase() = default;

private:
    std::string m_name;
};

template<Asset T>
class AssetRecord : public AssetRecordBase
{
public:
    AssetRecord(std::string name);

    AssetType type() const override;
    std::string_view typeName() const override;

    virtual const AssetLoader<T>& loader() const = 0;
};

template<Asset T>
AssetRecord<T>::AssetRecord(std::string name)
    : AssetRecordBase(std::move(name))
{
}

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
