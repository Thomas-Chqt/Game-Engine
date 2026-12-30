/*
 * ---------------------------------------------------
 * TextureTable.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "TextureTable.hpp"
#include "Graphics/Enums.hpp"

#include <Graphics/Sampler.hpp>

#include <cassert>
#include <cstdint>
#include <ranges>

constexpr uint32_t MAX_TEXTURES = 4096;
constexpr uint32_t SAMPLER_BINDING = 0;
constexpr uint32_t TEXTURE_BINDING = 1;

namespace GE
{

TextureTable::TextureTable(gfx::Device& device)
{
    m_layout = device.newParameterBlockLayout({
        .bindings = {
            { .type = gfx::BindingType::sampler,        .usages = gfx::BindingUsage::fragmentRead },
            { .type = gfx::BindingType::sampledTexture, .usages = gfx::BindingUsage::fragmentRead, .count = MAX_TEXTURES },
        }
    });
    m_parameterBlock = device.newParameterBlockPool({
        .maxBindingCount = {
            { gfx::BindingType::sampler, 1 },
            { gfx::BindingType::sampledTexture, MAX_TEXTURES },
        },
        .updateAfterBind = true
    })->get(m_layout);
    m_parameterBlock->setBinding(SAMPLER_BINDING, std::shared_ptr<gfx::Sampler>(device.newSampler({
        .sAddressMode = gfx::SamplerAddressMode::Repeat,
        .tAddressMode = gfx::SamplerAddressMode::Repeat,
        .rAddressMode = gfx::SamplerAddressMode::Repeat,
        .minFilter = gfx::SamplerMinMagFilter::Linear,
        .magFilter = gfx::SamplerMinMagFilter::Linear,
        .mipFilter = gfx::SamplerMipFilter::Linear
    })));

    m_freeTextureIndices = std::views::iota(uint32_t{0}, MAX_TEXTURES) | std::ranges::to<std::set>();
}

std::shared_ptr<gfx::ParameterBlockLayout> TextureTable::layout() const
{
    return m_layout;
}

void TextureTable::bind(gfx::CommandBuffer& commandBuffer, uint32_t index) const
{
    std::scoped_lock lock(m_mutex);
    commandBuffer.setParameterBlock(m_parameterBlock, index);
}

uint32_t TextureTable::addTexture(const std::shared_ptr<gfx::Texture>& texture)
{
    std::scoped_lock lock(m_mutex);

    assert(texture);
    assert(m_freeTextureIndices.empty() == false);

    const auto freeSlot = m_freeTextureIndices.begin();
    const uint32_t slot = *freeSlot;
    m_parameterBlock->setBinding(TEXTURE_BINDING, slot, texture);
    m_freeTextureIndices.erase(freeSlot);
    return slot;
}

void TextureTable::removeTexture(uint32_t slot)
{
    std::scoped_lock lock(m_mutex);

    assert(slot < MAX_TEXTURES);
    assert(m_freeTextureIndices.contains(slot) == false);

    m_parameterBlock->clearBinding(TEXTURE_BINDING, slot);
    m_freeTextureIndices.insert(slot);
}

} // namespace GE
