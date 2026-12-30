#pragma once

#include "Game-Engine/AssetTypes.hpp"
#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/ThreadPool.hpp"
#include "Game-Engine/AssetRegistry.hpp"

#include <Graphics/Device.hpp>

#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <variant>

namespace GE
{

class AssetContainerCache;
class TextureTable;

class AssetManager
{
public:
    AssetManager() = delete;
    AssetManager(const AssetManager&) = delete;
    AssetManager(AssetManager&&) = delete;

    AssetManager(ThreadPool&, gfx::Device&, AssetContainerCache&, const AssetRegistry&, TextureTable&);

    std::shared_future<void> acquire(AssetID);

    template<Asset T>
    std::shared_ptr<T> getRessource(AssetID) const;

    uint32_t getBindlessHandle(AssetID) const;

    void release(AssetID);

    uint32_t refCount(AssetID) const;
    bool isLoaded(AssetID) const;

    ~AssetManager(); // all assets must be released first

private:
    template<Asset T>
    struct Entry
    {
        std::shared_ptr<T> ressource;
        std::optional<uint32_t> bindlessHandle;
        uint32_t refCount = 0;
        std::shared_future<void> completion;
    };

    using VEntry = AssetTypes::wrapped<Entry>::into<std::variant>;

    ThreadPool* m_threads;
    gfx::Device* m_device;
    AssetContainerCache* m_containers;
    const AssetRegistry* m_registry;
    TextureTable& m_textureTable;

    std::map<AssetID, VEntry> m_entries;
    mutable std::mutex m_mutex;

public:
    AssetManager& operator=(const AssetManager&) = delete;
    AssetManager& operator=(AssetManager&&) = delete;
};

template<Asset T>
std::shared_ptr<T> AssetManager::getRessource(AssetID id) const
{
    std::scoped_lock lock(m_mutex);
    const auto it = m_entries.find(id);
    assert(it != m_entries.end());
    assert(std::holds_alternative<Entry<T>>(it->second));
    const auto& entry = std::get<Entry<T>>(it->second);
    assert(entry.completion.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
    return entry.ressource;
}

}
