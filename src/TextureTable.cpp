/*
 * ---------------------------------------------------
 * TextureTable.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "TextureTable.hpp"
#include "Graphics/Enums.hpp"

#include <cassert>
#include <cstdint>
#include <ranges>

constexpr uint32_t MAX_TEXTURES = 4096;

namespace GE
{

TextureTable::TextureTable(gfx::ParameterBlock* parameterBlock, uint32_t bindingIndex)
    : m_parameterBlock(parameterBlock)
    , m_bindingIndex(bindingIndex)
{
    assert(parameterBlock);
    assert(parameterBlock->layout()->bindings().at(m_bindingIndex).type == gfx::BindingType::sampledTexture);
    assert(parameterBlock->layout()->bindings().at(m_bindingIndex).count == MAX_TEXTURES);

    m_freeTextureIndices = std::views::iota(uint32_t{0}, MAX_TEXTURES) | std::ranges::to<std::set>();
}

} // namespace GE
