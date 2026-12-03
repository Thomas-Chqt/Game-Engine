#pragma once

#include "Game-Engine/AssetTypes.hpp"

#include <memory>

namespace gfx
{
class CommandBuffer;
class Device;
}

namespace GE
{

class AssetContainerCache;

struct AssetLoadContext
{
    gfx::Device& device;
    gfx::CommandBuffer& uploads;
    AssetContainerCache& containers;
};

template<Asset T>
class AssetLoader
{
public:
    // Returns the resource with dependency IDs populated and leases still empty.
    static std::shared_ptr<T> load(const typename AssetTraits<T>::Definition&, AssetLoadContext&);
};

}
