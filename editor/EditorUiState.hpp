#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace GE_Editor
{

struct EditorUiState
{
    bool projectPropertiesOpen = false;
    bool assetManagerWindowOpen = false;
    std::variant<std::string, uint64_t> viewportTexture = std::string("viewportBackBuffer");
};

} // namespace GE_Editor
