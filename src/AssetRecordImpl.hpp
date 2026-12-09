#pragma once

#include "Game-Engine/AssetTypes.hpp"
#include "Game-Engine/AssetLoader.hpp"
#include "Game-Engine/AssetRecord.hpp"

#include <concepts>

namespace GE
{

template<Asset T, std::derived_from<AssetLoader<T>> AssetLoaderT>
class AssetRecordImpl final : public AssetRecord<T>
{
public:
    const AssetLoader<T>& loader() const override;

    ~AssetRecordImpl() override = default;

private:
    AssetLoaderT m_loader;
};

}
