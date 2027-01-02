#pragma once

#include <uuid.h>

namespace GE
{

using AssetID = uuids::uuid;

inline constexpr auto BUILT_IN_CUBE_ID = *AssetID::from_string("c75a3228-1eb4-48e9-a3c3-68fd2dd19d6f");
inline constexpr auto BUILT_IN_DEFAULT_MATERIAL_ID = *AssetID::from_string("7d3509e7-7f5b-40d2-a198-a56014800ed7");
inline constexpr auto BUILT_IN_WHITE_TEXTURE_ID = *AssetID::from_string("e3ac412d-581c-41c7-a49d-1b1a3633af95");
inline constexpr auto BUILT_IN_NORMAL_TEXTURE_ID = *AssetID::from_string("e9c45667-b595-404c-8a09-d52e95a24cdf");

constexpr bool isBuiltInAsset(AssetID id)
{
    return id == BUILT_IN_CUBE_ID
        || id == BUILT_IN_DEFAULT_MATERIAL_ID
        || id == BUILT_IN_WHITE_TEXTURE_ID
        || id == BUILT_IN_NORMAL_TEXTURE_ID;
}

}
