#include "convert_asset.hpp"
#include "convert_vector.hpp" // IWYU pragma: keep

#include <Game-Engine/AssetID.hpp>
#include <Game-Engine/AssetRecord.hpp>
#include <Game-Engine/AssetRegistry.hpp>
#include <Game-Engine/AssetSource.hpp>
#include <Game-Engine/AssetTypes.hpp>

#include <Graphics/Enums.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <uuid.h>
#include <yaml-cpp/node/node.h>
#include <yaml-cpp/node/type.h>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace GE_Editor
{

namespace
{

bool isBuiltIn(GE::AssetID id)
{
    return id == GE::BUILT_IN_CUBE_ID || id == GE::BUILT_IN_DEFAULT_MATERIAL_ID
        || id == GE::BUILT_IN_WHITE_TEXTURE_ID || id == GE::BUILT_IN_NORMAL_TEXTURE_ID;
}

const std::string& requireScalar(const YAML::Node& node)
{
    if (!node.IsScalar())
        throw YAML::RepresentationException(node.Mark(), "expected an asset scalar");
    return node.Scalar();
}

const char* encodePixelFormat(gfx::PixelFormat format)
{
    switch (format) {
        case gfx::PixelFormat::RGBA8_unorm: return "RGBA8_unorm";
        case gfx::PixelFormat::RGBA8_sRGB: return "RGBA8_sRGB";
        default: throw std::runtime_error("unsupported asset pixel format");
    }
}

gfx::PixelFormat decodePixelFormat(const YAML::Node& node)
{
    const auto& format = requireScalar(node);
    if (format == "RGBA8_unorm")
        return gfx::PixelFormat::RGBA8_unorm;
    if (format == "RGBA8_sRGB")
        return gfx::PixelFormat::RGBA8_sRGB;
    throw YAML::RepresentationException(node.Mark(), "unsupported asset pixel format");
}

std::filesystem::path decodePath(const YAML::Node& node)
{
    const auto& path = requireScalar(node);
    if (path.empty() || path.find('\0') != std::string::npos)
        throw YAML::RepresentationException(node.Mark(), "invalid asset path");
    return path;
}

std::size_t decodeIndex(const YAML::Node& node)
{
    const auto& text = requireScalar(node);
    std::size_t index = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
    if (error != std::errc{} || end != text.data() + text.size())
        throw YAML::RepresentationException(node.Mark(), "invalid glTF asset index");
    return index;
}

GE::AssetID requireAssetUUID(const YAML::Node& node)
{
    if (auto id = parseAssetUUID(node))
        return *id;
    throw YAML::RepresentationException(node.Mark(), "invalid asset UUID");
}

// YAML mappings use key lookup through operator[].
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
YAML::Node encodeRecord(GE::AssetID id, const GE::AssetRecordBase& record)
{
    const auto source = record.source();
    if (!source)
        throw std::runtime_error(std::format("unsupported source for asset {}", uuids::to_string(id)));

    YAML::Node node;
    node["id"] = uuids::to_string(id);
    node["name"] = record.assetName();

    std::visit([&]<typename Source>(const Source& data) {
        if constexpr (std::is_same_v<Source, GE::GltfMeshSource>) {
            node["kind"] = "gltf_mesh";
            node["path"] = data.path.string();
            node["index"] = data.index;
            YAML::Node materials(YAML::NodeType::Sequence);
            for (const auto material : data.primitiveMaterials)
                materials.push_back(uuids::to_string(material));
            node["primitiveMaterials"] = materials;
        }
        else if constexpr (std::is_same_v<Source, GE::MaterialSource>) {
            node["kind"] = "material";
            node["baseColor"] = data.baseColor;
            node["metallic"] = data.metallic;
            node["roughness"] = data.roughness;
            node["emissiveColor"] = data.emissiveColor;
            node["baseColorTexture"] = uuids::to_string(data.baseColorTexture);
            node["metallicRoughnessTexture"] = uuids::to_string(data.metallicRoughnessTexture);
            node["normalTexture"] = uuids::to_string(data.normalTexture);
            node["emissiveTexture"] = uuids::to_string(data.emissiveTexture);
        }
        else if constexpr (std::is_same_v<Source, GE::FileTextureSource>) {
            node["kind"] = "file_texture";
            node["path"] = data.path.string();
            node["pixelFormat"] = encodePixelFormat(data.pixelFormat);
        }
        else if constexpr (std::is_same_v<Source, GE::GltfTextureSource>) {
            node["kind"] = "gltf_texture";
            node["path"] = data.path.string();
            node["index"] = data.index;
            node["pixelFormat"] = encodePixelFormat(data.pixelFormat);
        }
        else {
            static_assert(std::is_same_v<Source, GE::FlatColorTextureSource>);
            node["kind"] = "flat_color_texture";
            node["color"] = data.color;
            node["pixelFormat"] = encodePixelFormat(data.pixelFormat);
        }
    }, *source);
    return node;
}

GE::AssetSource decodeSource(const YAML::Node& node)
{
    const auto kind = requireScalar(node["kind"]);
    if (kind == "gltf_mesh") {
        auto path = decodePath(node["path"]);
        const auto index = decodeIndex(node["index"]);
        const auto materials = node["primitiveMaterials"];
        if (!materials.IsSequence() || materials.size() == 0)
            throw YAML::RepresentationException(materials.Mark(), "expected a nonempty primitiveMaterials sequence");
        std::vector<GE::AssetID> primitiveMaterials;
        primitiveMaterials.reserve(materials.size());
        for (const auto& material : materials)
            primitiveMaterials.push_back(requireAssetUUID(material));
        return GE::GltfMeshSource{
            .path = std::move(path),
            .index = index,
            .primitiveMaterials = std::move(primitiveMaterials)
        };
    }
    if (kind == "material") {
        const auto baseColor = node["baseColor"].as<glm::vec4>();
        const auto metallic = node["metallic"].as<float>();
        const auto roughness = node["roughness"].as<float>();
        const auto emissive = node["emissiveColor"].as<glm::vec3>();
        if (!std::isfinite(baseColor.x) || !std::isfinite(baseColor.y) || !std::isfinite(baseColor.z) || !std::isfinite(baseColor.w)
            || !std::isfinite(metallic) || !std::isfinite(roughness)
            || !std::isfinite(emissive.x) || !std::isfinite(emissive.y) || !std::isfinite(emissive.z))
            throw YAML::RepresentationException(node.Mark(), "non-finite material factor");
        return GE::MaterialSource{
            .baseColor = baseColor,
            .baseColorTexture = requireAssetUUID(node["baseColorTexture"]),
            .metallic = metallic,
            .roughness = roughness,
            .metallicRoughnessTexture = requireAssetUUID(node["metallicRoughnessTexture"]),
            .normalTexture = requireAssetUUID(node["normalTexture"]),
            .emissiveColor = emissive,
            .emissiveTexture = requireAssetUUID(node["emissiveTexture"])
        };
    }
    if (kind == "file_texture") {
        return GE::FileTextureSource{
            .path = decodePath(node["path"]),
            .pixelFormat = decodePixelFormat(node["pixelFormat"])
        };
    }
    if (kind == "gltf_texture") {
        return GE::GltfTextureSource{
            .path = decodePath(node["path"]),
            .index = decodeIndex(node["index"]),
            .pixelFormat = decodePixelFormat(node["pixelFormat"])
        };
    }
    if (kind == "flat_color_texture") {
        const auto color = node["color"].as<glm::vec4>();
        const auto isChannel = [](float value) { return value >= 0.0f && value <= 1.0f; };
        if (!isChannel(color.x) || !isChannel(color.y) || !isChannel(color.z) || !isChannel(color.w))
            throw YAML::RepresentationException(node["color"].Mark(), "flat color channels must be between zero and one");
        return GE::FlatColorTextureSource{
            .color = color,
            .pixelFormat = decodePixelFormat(node["pixelFormat"])
        };
    }
    throw YAML::RepresentationException(node["kind"].Mark(), "unsupported asset kind: " + kind);
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

}

std::optional<GE::AssetID> parseAssetUUID(const YAML::Node& node)
{
    if (!node || !node.IsScalar())
        return std::nullopt;
    const auto& text = node.Scalar();
    if (text.size() != 36 || text.at(8) != '-' || text.at(13) != '-' || text.at(18) != '-' || text.at(23) != '-')
        return std::nullopt;
    // The library requires exactly 32 hex digits but also accepts misplaced dashes.
    const auto id = GE::AssetID::from_string(text);
    if (!id || id->is_nil())
        return std::nullopt;
    return id;
}

YAML::Node encodeAssetRecords(const GE::AssetRegistry& registry, std::vector<GE::AssetID> pending)
{
    std::unordered_set<GE::AssetID> visited;
    std::map<GE::AssetID, const GE::AssetRecordBase*> reachable;
    while (!pending.empty()) {
        const auto id = pending.back();
        pending.pop_back();
        if (!visited.insert(id).second)
            continue;

        const auto it = registry.records().find(id);
        if (it == registry.records().end())
            throw std::runtime_error(std::format("missing asset {}", uuids::to_string(id)));
        if (!isBuiltIn(id))
            reachable.emplace(id, it->second.get());
        for (const auto dependency : it->second->dependencies())
            pending.push_back(dependency);
    }

    YAML::Node assets(YAML::NodeType::Sequence);
    for (const auto& [id, record] : reachable)
        assets.push_back(encodeRecord(id, *record));
    return assets;
}

bool decodeAssetRecords(const YAML::Node& node, GE::AssetRegistry& registry)
{
    if (!node.IsSequence())
        return false;
    GE::AssetRegistry decoded;
    // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access) YAML mapping keys.
    for (const auto& entry : node) {
        if (!entry.IsMap())
            return false;
        const auto id = requireAssetUUID(entry["id"]);
        if (decoded.records().contains(id))
            throw YAML::RepresentationException(entry["id"].Mark(), "duplicate or built-in asset UUID: " + uuids::to_string(id));
        const auto& name = requireScalar(entry["name"]);
        decoded.registerAsset(id, name, decodeSource(entry));
    }
    // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

    for (const auto& [id, record] : decoded.records()) {
        const auto expectedType = record->type() == GE::AssetType::mesh ? GE::AssetType::material : GE::AssetType::texture;
        for (const auto dependency : record->dependencies()) {
            const auto it = decoded.records().find(dependency);
            if (it == decoded.records().end() || it->second->type() != expectedType)
                throw YAML::RepresentationException(node.Mark(), std::format(
                    "asset {} references a missing or wrong-type dependency {}", uuids::to_string(id), uuids::to_string(dependency)));
        }
    }
    registry = std::move(decoded);
    return true;
}

}
