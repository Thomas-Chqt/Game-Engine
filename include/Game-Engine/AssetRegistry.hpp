#pragma once

#include "Game-Engine/AssetRecord.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <cassert>

namespace GE
{

class AssetRegistry
{
public:
    AssetRegistry();
    AssetRegistry(const AssetRegistry&) = delete;
    AssetRegistry(AssetRegistry&&) = default;

    inline const auto& records() const { return m_records; };

    AssetID registerAsset(std::string name, AssetSource source);
    void registerAsset(AssetID id, std::string name, AssetSource source);

    const AssetRecordBase& get(AssetID) const;

    template<Asset T>
    const AssetRecord<T>& get(AssetID) const;

    void insert(AssetRegistry&&);

    ~AssetRegistry() = default;

private:
    void insertRecord(AssetID, std::unique_ptr<AssetRecordBase>);

    std::unordered_map<AssetID, std::unique_ptr<AssetRecordBase>> m_records;

public:
    AssetRegistry& operator=(const AssetRegistry&) = delete;
    AssetRegistry& operator=(AssetRegistry&&) = default;
};

template<Asset T>
const AssetRecord<T>& AssetRegistry::get(AssetID id) const
{
    const AssetRecordBase& base = get(id);
    assert(dynamic_cast<const AssetRecord<T>*>(&base));
    return static_cast<const AssetRecord<T>&>(base);
}

}
