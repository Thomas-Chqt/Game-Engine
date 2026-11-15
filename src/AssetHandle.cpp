#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetManager.hpp"

#include <utility>

namespace GE
{

AssetLease::AssetLease(AssetManager* manager, AssetID id, std::shared_future<void> completion)
    : m_manager(manager), m_id(id), m_completion(std::move(completion))
{
    assert(m_manager);
    assert(m_completion.valid());
}

AssetLease::AssetLease(const AssetLease& other)
    : m_manager(other.m_manager), m_id(other.m_id), m_completion(other.m_completion)
{
    if (m_manager)
        m_manager->retain(m_id);
}

AssetLease::AssetLease(AssetLease&& other) noexcept
    : m_manager(std::exchange(other.m_manager, nullptr))
    , m_id(other.m_id)
    , m_completion(std::move(other.m_completion))
{
}

std::shared_future<void> AssetLease::completion() const
{
    assert(m_manager);
    return m_completion;
}

AssetLease::~AssetLease() noexcept
{
    if (m_manager)
        m_manager->unloadAsset(m_id);
}

AssetLease& AssetLease::operator=(const AssetLease& other)
{
    AssetLease copy(other);
    return *this = std::move(copy);
}

AssetLease& AssetLease::operator=(AssetLease&& other) noexcept
{
    if (this != &other) {
        if (m_manager)
            m_manager->unloadAsset(m_id);
        m_manager = std::exchange(other.m_manager, nullptr);
        m_id = other.m_id;
        m_completion = std::move(other.m_completion);
    }
    return *this;
}

}
