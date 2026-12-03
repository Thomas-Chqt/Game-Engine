#include "Game-Engine/AssetRegistry.hpp"

#include <utility>

namespace GE
{

const AssetRecordBase* AssetRegistry::find(AssetID id) const
{
    const auto entry = m_records.find(id);
    return entry == m_records.end() ? nullptr : entry->second.get();
}

std::vector<AssetID> AssetRegistry::ids() const
{
    std::vector<AssetID> ids;
    ids.reserve(m_records.size());
    for (const auto& entry : m_records)
        ids.push_back(entry.first);
    return ids;
}

AssetID AssetRegistry::add(std::unique_ptr<AssetRecordBase> record)
{
    const auto id = uuids::uuid_system_generator{}();
    insert(id, std::move(record));
    return id;
}

}
