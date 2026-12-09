#pragma once

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/AssetLease.hpp"

#include <memory>

namespace GE
{

template<typename T>
struct AssetHandle
{
    AssetID id;
    std::shared_ptr<AssetLease<T>> lease;
};

}
