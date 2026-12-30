#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetRecord.hpp"
#include "Game-Engine/TypeList.hpp"
#include "AssetLoader.hpp"
#include "TextureTable.hpp"

#include <Graphics/CommandBufferPool.hpp>

#include <cassert>
#include <chrono>
#include <memory>
#include <utility>

namespace GE
{

using namespace std::chrono_literals;

AssetManager::AssetManager(
    ThreadPool& threads, gfx::Device& device, AssetContainerCache& containers,
    const AssetRegistry& registry, TextureTable& textureTable
)
    : m_threads(&threads)
    , m_device(&device)
    , m_containers(&containers)
    , m_registry(&registry)
    , m_textureTable(textureTable)
{
}

std::shared_future<void> AssetManager::acquire(AssetID id)
{
    const auto retain = [](auto& entry) {
        ++entry.refCount;
        return entry.completion;
    };

    {
        std::scoped_lock lock(m_mutex);
        if (const auto it = m_entries.find(id); it != m_entries.end())
            return std::visit(retain, it->second);
    }

    const AssetRecordBase& record = m_registry->get(id);
    // Keep an owner outside the lock if submit throws and destroys the task.
    auto dependencyHandles = std::make_shared<std::map<AssetID, AssetHandleBase>>();
    for (AssetID dependency : record.dependencies())
        dependencyHandles->try_emplace(dependency, dependency, *this);

    std::shared_future<void> completion;
    forEachType<AssetTypes>([&]<typename T>() {
        auto assetRecord = dynamic_cast<const AssetRecord<T>*>(&record);
        if (assetRecord == nullptr)
            return;

        const auto& loader = assetRecord->loader();
        std::scoped_lock lock(m_mutex);
        auto [it, inserted] = m_entries.try_emplace(id);
        if (inserted) {
            auto& entry = it->second.emplace<Entry<T>>();
            try {
                entry.completion = m_threads->submit([this, &loader, &entry, dependencyHandles] {
                    // Release temporary acquisitions before the future becomes ready.
                    auto dependencies = std::move(*dependencyHandles);
                    auto commandBufferPool = m_device->newCommandBufferPool();
                    assert(commandBufferPool);
                    auto commandBuffer = commandBufferPool->get();
                    assert(commandBuffer);
                    auto resource = loader.load(*m_containers, *m_device, *commandBuffer, dependencies);
                    m_device->submitCommandBuffers(commandBuffer);

                    if constexpr (std::same_as<T, gfx::Texture>)
                        entry.bindlessHandle = m_textureTable.addTexture(resource);
                    entry.ressource = std::move(resource);
                });
            }
            catch (...) {
                m_entries.erase(it);
                throw;
            }
        }

        completion = std::visit(retain, it->second);
    });
    return completion;
}

uint32_t AssetManager::getBindlessHandle(AssetID id) const
{
    std::scoped_lock lock(m_mutex);
    const auto it = m_entries.find(id);
    assert(it != m_entries.end());
    assert(std::holds_alternative<Entry<gfx::Texture>>(it->second));
    const auto& entry = std::get<Entry<gfx::Texture>>(it->second);
    assert(entry.completion.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
    assert(entry.bindlessHandle);
    return *entry.bindlessHandle;
}

void AssetManager::release(AssetID id)
{
    std::shared_future<void> completion;
    {
        std::scoped_lock lock(m_mutex);
        const auto it = m_entries.find(id);
        assert(it != m_entries.end());
        completion = std::visit([](auto& entry) -> std::shared_future<void> {
            assert(entry.refCount > 0);
            if (--entry.refCount == 0) {
                assert(entry.completion.valid());
                return entry.completion;
            }
            return {};
        }, it->second);
    }

    if (!completion.valid())
        return;
    completion.wait();

    decltype(m_entries)::node_type node;
    {
        std::scoped_lock lock(m_mutex);
        // Another release may already have retired this load and a new one may be pending.
        const auto it = m_entries.find(id);
        if (it == m_entries.end())
            return;
        if (std::visit([](const auto& entry) {
            return entry.refCount != 0 || entry.completion.wait_for(0s) != std::future_status::ready;
        }, it->second))
            return;

        node = m_entries.extract(it);
    }

    if (auto* texture = std::get_if<Entry<gfx::Texture>>(&node.mapped()); texture && texture->bindlessHandle)
        m_textureTable.removeTexture(*texture->bindlessHandle);
}

uint32_t AssetManager::refCount(AssetID id) const
{
    std::scoped_lock lock(m_mutex);
    const auto it = m_entries.find(id);
    if (it == m_entries.end())
        return 0;
    return std::visit([](const auto& entry) { return entry.refCount; }, it->second);
}

bool AssetManager::isLoaded(AssetID id) const
{
    std::scoped_lock lock(m_mutex);
    const auto it = m_entries.find(id);
    if (it == m_entries.end())
        return false;
    return std::visit([](const auto& entry) {
        return entry.completion.wait_for(0s) == std::future_status::ready && entry.ressource != nullptr;
    }, it->second);
}

AssetManager::~AssetManager()
{
    assert(m_entries.empty());
}

}
