#pragma once

#include <Game-Engine/AssetID.hpp>

#include <yaml-cpp/yaml.h>

#include <optional>
#include <vector>

namespace GE { class AssetRegistry; }

namespace GE_Editor
{

std::optional<GE::AssetID> parseAssetUUID(const YAML::Node&);
YAML::Node encodeAssetRecords(const GE::AssetRegistry&, std::vector<GE::AssetID> pending);
bool decodeAssetRecords(const YAML::Node&, GE::AssetRegistry&);

}
