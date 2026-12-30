#pragma once

#include "Game-Engine/AssetHandle.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>

namespace gfx
{
class CommandBuffer;
class Device;
}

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
    virtual std::size_t dependencyCount() const = 0;
    virtual AssetID dependency(std::size_t index) const = 0;

    virtual std::shared_ptr<T> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>& dependencies
    ) const = 0;

    virtual ~AssetLoader() = default;
};

}
