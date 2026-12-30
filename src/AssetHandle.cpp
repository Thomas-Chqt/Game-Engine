#include "Game-Engine/AssetHandle.hpp"

#include <utility>

namespace GE
{

using namespace std::chrono_literals;

AssetHandleBase::AssetHandleBase(AssetID id)
    : m_id(id)
{
}

AssetHandleBase::AssetHandleBase(AssetID id, AssetManager& manager)
    : m_assetManager(&manager)
    , m_id(id)
    , m_completion(manager.acquire(id))
{
}

AssetHandleBase::AssetHandleBase(const AssetHandleBase& other)
    : m_assetManager(other.m_assetManager)
    , m_id(other.m_id)
{
    if (m_assetManager != nullptr)
        m_completion = m_assetManager->acquire(m_id);
}

AssetHandleBase::AssetHandleBase(AssetHandleBase&& other) noexcept
    : m_assetManager(std::exchange(other.m_assetManager, nullptr))
    , m_id(other.m_id)
    , m_completion(std::move(other.m_completion))
{
}

AssetID AssetHandleBase::id() const
{
    return m_id;
}

const std::shared_future<void>& AssetHandleBase::completion() const
{
    return m_completion;
}

bool AssetHandleBase::isValid() const
{
    return m_completion.valid();
}

bool AssetHandleBase::isReady() const
{
    assert(isValid());
    return m_completion.wait_for(0s) == std::future_status::ready;
}

AssetHandleBase::~AssetHandleBase()
{
    if (m_assetManager != nullptr)
        m_assetManager->release(m_id);
}

AssetHandleBase& AssetHandleBase::operator = (const AssetHandleBase& other)
{
    if (this != &other)
        *this = AssetHandleBase(other);
    return *this;
}

AssetHandleBase& AssetHandleBase::operator = (AssetHandleBase&& other) noexcept
{
    if (this != &other) {
        if (m_assetManager != nullptr)
            m_assetManager->release(m_id);
        m_assetManager = std::exchange(other.m_assetManager, nullptr);
        m_id = other.m_id;
        m_completion = std::move(other.m_completion);
    }
    return *this;
}

template<>
AssetHandle<Mesh>::AssetHandle()
    : AssetHandleBase(BUILT_IN_CUBE_ID)
{
}

template<>
AssetHandle<Material>::AssetHandle()
    : AssetHandleBase(BUILT_IN_DEFAULT_MATERIAL_ID)
{
}

template<>
AssetHandle<gfx::Texture>::AssetHandle()
    : AssetHandleBase(BUILT_IN_WHITE_TEXTURE_ID)
{
}

}
