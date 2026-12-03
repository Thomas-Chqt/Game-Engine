#pragma once

#include <Game-Engine/AssetID.hpp>

#include <yaml-cpp/yaml.h>

#include <cstddef>
#include <unordered_map>
#include <vector>

namespace GE { class AssetRegistry; }

namespace GE_Editor
{

using AssetSaveIndices = std::unordered_map<GE::AssetID, std::size_t>;
using AssetLoadIDs = std::vector<GE::AssetID>;

// Assign all file-local indices before encoding records or scene components.
YAML::Node encodeAssetRecords(const GE::AssetRegistry&, AssetSaveIndices&);

// Allocate project UUIDs and resolve built-in entries before decoding references.
bool decodeAssetRecords(const YAML::Node&, GE::AssetRegistry&, AssetLoadIDs&);

}
