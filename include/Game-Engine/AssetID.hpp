#pragma once

#include <cstdint>
#include <limits>

namespace GE
{

using AssetID = uint64_t;

constexpr AssetID BUILT_IN_CUBE_ID = 0;
constexpr AssetID BUILT_IN_WHITE_TEXTURE_ID = 1;
constexpr AssetID BUILT_IN_DEFAULT_MATERIAL_ID = std::numeric_limits<AssetID>::max() - 2;
constexpr AssetID BUILT_IN_NORMAL_TEXTURE_ID = std::numeric_limits<AssetID>::max() - 1;

}
