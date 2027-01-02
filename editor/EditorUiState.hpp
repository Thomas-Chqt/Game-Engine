#pragma once

#include "imgui_render/selection_gizmo.hpp"
#include "imgui_render/ui_state.hpp"
#include "imgui_render/viewport_toolbar.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace GE_Editor
{

struct EditorUiState
{
    bool projectPropertiesOpen = false;
    bool assetManagerWindowOpen = false;
    GizmoSettings gizmoSettings;
    SelectionGizmo selectionGizmo;
    AssetBrowserState assetBrowser;
    ComponentInspectorState componentInspector;
    SceneGraphState sceneGraph;
    std::optional<std::size_t> sceneToRename;
    std::vector<char> sceneNameBuffer;
    std::string statusMessage;
    double statusUntil = 0.0;
    std::variant<std::string, uint64_t> viewportTexture = std::string("viewportBackBuffer");
};

} // namespace GE_Editor
