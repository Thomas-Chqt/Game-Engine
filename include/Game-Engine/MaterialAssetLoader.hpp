#pragma once

#include "Game-Engine/AssetLoader.hpp"
#include "Game-Engine/AssetLocation.hpp"
#include "Game-Engine/Material.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <variant>

namespace GE
{

enum class BuiltInMaterial : uint8_t { defaultMaterial };

template<>
class AssetLoader<Material> : public AssetLoaderBase<Material>
{
public:
    AssetLoader(const AssetLoader&) = delete;
    AssetLoader(AssetLoader&&) = default;

    AssetLoader(gfx::Device*, AssetManager*, const AssetLocation<Material>&);
    AssetLoader(gfx::Device*, AssetManager*, BuiltInMaterial);

    std::shared_ptr<Material> load(std::span<const AssetHandle>) const;

    ~AssetLoader() = default;

private:
    std::variant<AssetLocation<Material>, BuiltInMaterial> m_source;

public:
    AssetLoader& operator=(const AssetLoader&) = delete;
    AssetLoader& operator=(AssetLoader&&) = default;
};

}
