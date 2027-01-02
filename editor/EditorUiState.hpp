#pragma once

#include "imgui_render/ui_state.hpp"
#include "imgui_render/viewport_toolbar.hpp"

#include <cstdint>
#include <string>
#include <variant>

namespace GE_Editor
{

struct EditorUiState
{
    bool projectPropertiesOpen = false;
    bool assetManagerWindowOpen = false;
    GizmoSettings gizmoSettings;
    AssetBrowserState assetBrowser;
    ComponentInspectorState componentInspector;
    SceneGraphState sceneGraph;
    std::string statusMessage;
    double statusUntil = 0.0;
    std::variant<std::string, uint64_t> viewportTexture = std::string("viewportBackBuffer");
};

} // namespace GE_Editor
