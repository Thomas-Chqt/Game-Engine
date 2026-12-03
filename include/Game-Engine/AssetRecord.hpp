#pragma once

#include "Game-Engine/AssetDefinitions.hpp"
#include "Game-Engine/AssetTypes.hpp"

#include <functional>
#include <string>
#include <string_view>

namespace GE
{

using AssetDependencyVisitor = std::function<void(AssetID)>;

class AssetRecordBase
{
public:
    virtual ~AssetRecordBase() = default;

    std::string name;

    virtual AssetType type() const = 0;
    virtual std::string_view typeName() const = 0;
    virtual void visitDependencies(const AssetDependencyVisitor&) const = 0;
};

template<Asset T>
class AssetRecord final : public AssetRecordBase
{
public:
    typename AssetTraits<T>::Definition definition;

    AssetType type() const override { return AssetTraits<T>::type; }
    std::string_view typeName() const override { return AssetTraits<T>::name; }
    void visitDependencies(const AssetDependencyVisitor&) const override;
};

// Enumerate the references in the definition. The mesh keeps primitive order
// and the material keeps its named texture fields.
template<> void AssetRecord<Mesh>::visitDependencies(const AssetDependencyVisitor&) const;
template<> void AssetRecord<Material>::visitDependencies(const AssetDependencyVisitor&) const;
template<> void AssetRecord<gfx::Texture>::visitDependencies(const AssetDependencyVisitor&) const;

}
