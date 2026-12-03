#pragma once

#include "Game-Engine/AssetRecord.hpp"

#include <memory>
#include <unordered_map>
#include <vector>

namespace GE
{

class AssetRegistry
{
public:
    AssetRegistry() = default;
    AssetRegistry(AssetRegistry&&) = default;
    AssetRegistry& operator=(AssetRegistry&&) = default;

    const AssetRecordBase* find(AssetID) const;
    std::vector<AssetID> ids() const;

    AssetID add(std::unique_ptr<AssetRecordBase>);

    // Used for reserved built-in UUIDs and IDs allocated before decoding references.
    void insert(AssetID, std::unique_ptr<AssetRecordBase>);

    // Preserves the ID and asset type. Runtime refresh belongs to AssetManager.
    void replace(AssetID, std::unique_ptr<AssetRecordBase>);

    // Takes ownership of fresh records, preserving their UUIDs.
    void adopt(AssetRegistry&&);

private:
    std::unordered_map<AssetID, std::unique_ptr<AssetRecordBase>> m_records;
};

void registerBuiltInAssets(AssetRegistry&);

}
