#include "Game-Engine/AssetRecord.hpp"

namespace GE
{

template<>
void AssetRecord<Mesh>::visitDependencies(const AssetDependencyVisitor& visit) const
{
    if (const auto* source = std::get_if<GltfMeshSource>(&definition)) {
        for (AssetID material : source->primitiveMaterials)
            visit(material);
    }
    else {
        visit(BUILT_IN_DEFAULT_MATERIAL_ID);
    }
}

template<>
void AssetRecord<Material>::visitDependencies(const AssetDependencyVisitor& visit) const
{
    visit(definition.baseColorTexture);
    visit(definition.metallicRoughnessTexture);
    visit(definition.normalTexture);
    visit(definition.emissiveTexture);
}

template<>
void AssetRecord<gfx::Texture>::visitDependencies(const AssetDependencyVisitor&) const
{
}

}
