#pragma once

#include "Game-Engine/AssetRecord.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <memory>
#include <unordered_map>
#include <cassert>

namespace GE
{

class AssetRegistry
{
public:
    AssetRegistry() = default;
    AssetRegistry(const AssetRegistry&) = delete;
    AssetRegistry(AssetRegistry&&) = default;

    inline const auto& records() const { return m_records; };

    AssetID add(std::unique_ptr<AssetRecordBase>);

    const AssetRecordBase& get(AssetID) const;

    template<Asset T>
    const AssetRecord<T>& get(AssetID) const;

    void insert(AssetRegistry&&);

    ~AssetRegistry() = default;

private:
    std::unordered_map<AssetID, std::unique_ptr<AssetRecordBase>> m_records;

public:
    AssetRegistry& operator=(const AssetRegistry&) = delete;
    AssetRegistry& operator=(AssetRegistry&&) = default;
};

template<Asset T>
const AssetRecord<T>& AssetRegistry::get(AssetID id) const
{
    const AssetRecordBase& base = get(id);
    assert(typeid(base) == typeid(AssetRecord<T>));
    return static_cast<AssetRecord<T>&>(base);
}

}
