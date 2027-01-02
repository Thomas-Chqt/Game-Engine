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
    std::string statusMessage;
    double statusUntil = 0.0;
    std::variant<std::string, uint64_t> viewportTexture = std::string("viewportBackBuffer");
};

} // namespace GE_Editor
