#pragma once

#include "Game-Engine/AssetTypes.hpp"

#include <Graphics/Texture.hpp>

namespace GE
{

struct Mesh;
struct Material;

class AssetLeaseBase
{
public:
    virtual AssetType type() const = 0;
    virtual std::string_view typeName() const = 0;

    virtual ~AssetLeaseBase() = default;
};

template<Asset T>
class AssetLease : public AssetLeaseBase {};

template<>
class AssetLease<Mesh> : public AssetLeaseBase
{
public:
    AssetType type() const override;
    std::string_view typeName() const override;

    ~AssetLease() override = default;
};

template<>
class AssetLease<Material> : public AssetLeaseBase
{
public:
    AssetType type() const override;
    std::string_view typeName() const override;

    ~AssetLease() override = default;
};

template<>
class AssetLease<gfx::Texture> : public AssetLeaseBase
{
public:
    AssetType type() const override;
    std::string_view typeName() const override;

    ~AssetLease() override = default;
};

}
