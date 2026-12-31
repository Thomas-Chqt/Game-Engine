/*
 * ---------------------------------------------------
 * TextureTable.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#ifndef TEXTURETABLE_HPP
#define TEXTURETABLE_HPP

// Graphics/Sampler.hpp uses std::numeric_limits without including <limits>.
#include <limits>

#include <Graphics/CommandBuffer.hpp>
#include <Graphics/Device.hpp>
#include <Graphics/ParameterBlock.hpp>
#include <Graphics/ParameterBlockLayout.hpp>
#include <Graphics/ParameterBlockPool.hpp>
#include <Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <set>

namespace GE
{

class TextureTable
{
public:
    TextureTable() = delete;
    TextureTable(const TextureTable&) = delete;
    TextureTable(TextureTable&&) = delete;

    explicit TextureTable(gfx::Device&);

    std::shared_ptr<gfx::ParameterBlockLayout> layout() const; // TODO return std::shared_ptr<const gfx::ParameterBlockLayout>
    void bind(gfx::CommandBuffer&, uint32_t index) const;

    uint32_t addTexture(const std::shared_ptr<gfx::Texture>&);
    void removeTexture(uint32_t slot);

    ~TextureTable() = default;

private:
    std::shared_ptr<gfx::ParameterBlockLayout> m_layout;
    std::shared_ptr<gfx::ParameterBlock> m_parameterBlock;
    std::set<uint32_t> m_freeTextureIndices;

    mutable std::mutex m_mutex;

public:
    TextureTable& operator=(const TextureTable&) = delete;
    TextureTable& operator=(TextureTable&&) = delete;
};

} // namespace GE

#endif // TEXTURETABLE_HPP
