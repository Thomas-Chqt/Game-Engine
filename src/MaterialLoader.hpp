#ifndef MATERIALLOADER_HPP
#define MATERIALLOADER_HPP

#include "AssetLoader.hpp"
#include "Game-Engine/AssetSource.hpp"

namespace GE
{

class MaterialLoader : public AssetLoader<Material>
{
public:
    MaterialLoader() = delete;
    MaterialLoader(const MaterialLoader&) = delete;
    MaterialLoader(MaterialLoader&&) = delete;

    MaterialLoader(MaterialSource);

    const MaterialSource& sourceData() const;

    std::size_t dependencyCount() const override;
    AssetID dependency(std::size_t index) const override;

    std::shared_ptr<Material> load(
        AssetContainerCache&, const gfx::Device&, gfx::CommandBuffer&,
        const std::map<AssetID, AssetHandleBase>& dependencies
    ) const override;

    ~MaterialLoader() override = default;

private:
    MaterialSource m_sourceData;

public:
    MaterialLoader& operator = (const MaterialLoader&) = delete;
    MaterialLoader& operator = (MaterialLoader&&) = delete;
};

}

#endif // MATERIALLOADER_HPP
