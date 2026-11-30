#pragma once

#include "Game-Engine/AssetRecord.hpp"

#include <cstdint>
#include <vector>
#include <memory>

namespace GE
{

class AssetRegistry
{
public:
    AssetRegistry() = default;
    AssetRegistry(const AssetRegistry&) = default;
    AssetRegistry(AssetRegistry&&) = default;

    // return a list of remaped record, like ones that was already in the registry get remaped to the orignal one
    std::vector<std::pair<AssetRecordBase, AssetRecordBase>> insert(const AssetRegistry&);

    auto assetDependencies(AssetRecordBase&) const;

    ~AssetRegistry() = default;

private:
    std::vector<std::unique_ptr<AssetRecordBase>> m_records;
    std::vector<uint64_t> m_dependencies;

public:
    AssetRegistry& operator = (const AssetRegistry&) = default;
    AssetRegistry& operator = (AssetRegistry&&) = default;
};

}
