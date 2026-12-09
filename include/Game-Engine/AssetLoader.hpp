#pragma once

#include "Game-Engine/AssetTypes.hpp"

#include <Graphics/Device.hpp>
#include <Graphics/CommandBuffer.hpp>

#include <cstdint>
#include <memory>

namespace GE
{

class AssetContainerCache;

enum class BuiltInMeshId : uint8_t
{
    cube
};

template<Asset T>
class AssetLoader
{
public:
    virtual std::shared_ptr<T> load(AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&) const = 0;
    virtual ~AssetLoader() = default;
};

}
