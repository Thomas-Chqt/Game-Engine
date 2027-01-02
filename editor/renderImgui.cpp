/*
 * ---------------------------------------------------
 * renderImgui.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "Editor.hpp"
#include "EditorTheme.hpp"
#include "EditorUiState.hpp"
#include "imgui_render/browser_grid.hpp"
#include "ImGuizmo.h"
#include "imgui_render/imgui_render.hpp"

#include <Game-Engine/AssetManager.hpp>
#include <Game-Engine/Components.hpp>
#include <Game-Engine/ECSRegistry.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/Scene.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <imgui.h>
#include <gfx_imgui/gfx_imgui.hpp>

#include <tracy/Tracy.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

constexpr float VIEW_MANIPULATE_SIZE = 64.0f;
constexpr float VIEW_MANIPULATE_PADDING = 4.0f;
constexpr float VIEW_MANIPULATE_ORBIT_DISTANCE = 8.0f;

namespace GE_Editor
{

void Editor::renderImgui(float deltaTime)
{
    ZoneScopedN("Editor::renderImgui");

    auto& ui = *m_uiState;
    auto& registry = m_editorRootScene.ecsRegistry();
    ImGuiIO& io = ImGui::GetIO();
    const auto [width, height] = window().size();
    const auto [framebufferWidth, framebufferHeight] = window().frameBufferSize();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DisplayFramebufferScale = ImVec2(
        width > 0 ? static_cast<float>(framebufferWidth) / static_cast<float>(width) : 1.0f,
        height > 0 ? static_cast<float>(framebufferHeight) / static_cast<float>(height) : 1.0f
    );

    io.DeltaTime = std::max(deltaTime, 0.00001f);

    if (io.WantSetMousePos)
        window().setCursorPos(io.MousePos.x, io.MousePos.y);

    if ((io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange) == 0)
    {
        const ImGuiMouseCursor imguiCursor = ImGui::GetMouseCursor();
        const bool cursorVisible = imguiCursor != ImGuiMouseCursor_None && io.MouseDrawCursor == false;
        window().setCursorVisibility(cursorVisible);
        if (cursorVisible)
        {
            GE::Window::CursorShape cursorShape = GE::Window::CursorShape::arrow;
            switch (imguiCursor)
            {
                case ImGuiMouseCursor_Arrow:      cursorShape = GE::Window::CursorShape::arrow; break;
                case ImGuiMouseCursor_TextInput:  cursorShape = GE::Window::CursorShape::textInput; break;
                case ImGuiMouseCursor_ResizeAll:  cursorShape = GE::Window::CursorShape::resizeAll; break;
                case ImGuiMouseCursor_ResizeNS:   cursorShape = GE::Window::CursorShape::resizeNS; break;
                case ImGuiMouseCursor_ResizeEW:   cursorShape = GE::Window::CursorShape::resizeEW; break;
                case ImGuiMouseCursor_ResizeNESW: cursorShape = GE::Window::CursorShape::resizeNESW; break;
                case ImGuiMouseCursor_ResizeNWSE: cursorShape = GE::Window::CursorShape::resizeNWSE; break;
                case ImGuiMouseCursor_Hand:       cursorShape = GE::Window::CursorShape::hand; break;
                case ImGuiMouseCursor_NotAllowed: cursorShape = GE::Window::CursorShape::notAllowed; break;
                case ImGuiMouseCursor_None:
                case ImGuiMouseCursor_COUNT:
                default:
                    std::unreachable();
            }
            window().setCursorShape(cursorShape);
        }
    }

    TracyCZoneN(imguiNewFrameCtx, "Application::imgui new frame", true);
    gfx::imgui::newFrame(device());
    TracyCZoneEnd(imguiNewFrameCtx);

    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
    ImGui::DockSpaceOverViewport();

    const bool canRun = !m_game && m_editorRootScene.activeCamera();
    const bool canSave = m_projectFilePath.has_value() && !m_projectFilePath->empty();
    const auto save = [this, &ui] {
        try {
            saveProject();
            ui.statusMessage = "Project saved";
            ui.statusUntil = ImGui::GetTime() + 3.0;
        }
        catch (const std::exception& error) {
            ui.statusMessage = std::format("Save failed: {}", error.what());
            ui.statusUntil = ImGui::GetTime() + 8.0;
        }
    };
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File")) {
            ImGui::MenuItem("New", nullptr, false, false);
            ImGui::MenuItem("Open", nullptr, false, false);
            if (ImGui::MenuItem("Save", nullptr, false, canSave)) save();
            ImGui::EndMenu();
        }
        menuFromPath(std::to_array<MenuItem>({
            {"Project/Properties",        [&ui]{ ui.projectPropertiesOpen = true; }},
            {"Project/Reload script library", m_scriptLibPath.has_value() && std::filesystem::exists(*m_scriptLibPath) && !m_game.has_value() ? [this]() { reloadScriptLib(); } : std::function<void()>()},
            {"Project/Run",               canRun ? [this]() { startGame(); } : std::function<void()>()},
            {"Project/Stop",              m_game.has_value() ? [this]() { stopGame(); } : std::function<void()>()},
            {"Debug/Asset manager",       [&ui]{ ui.assetManagerWindowOpen = true; }},
        }));
        if (ImGui::GetTime() < ui.statusUntil) {
            ImGui::Separator();
            ImGui::TextUnformatted(ui.statusMessage.c_str());
        }
        ImGui::EndMainMenuBar();
    }

    bool selectionGizmoRendered = false;
    if (ImGui::Begin("viewport"))
    {
        ZoneScopedN("ImGuiWindow(\"viewport\")");

        const bool selectAll = !m_game && selectAllShortcut();
        if (selectAll)
            selectAllEntities();

        ImVec2 cursorPos = ImGui::GetCursorScreenPos();
        ImVec2 contentRegionAvai = ImGui::GetContentRegionAvail();

        ImGuizmo::SetRect(cursorPos.x, cursorPos.y, contentRegionAvai.x, contentRegionAvai.y);

        uint32_t newWidth = contentRegionAvai.x <= 0 ? 1 : static_cast<uint32_t>(contentRegionAvai.x);
        uint32_t newHeight = contentRegionAvai.y <= 0 ? 1 : static_cast<uint32_t>(contentRegionAvai.y);

        ImGui::Image(&ui.viewportTexture, contentRegionAvai);
        const bool viewportImageClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);

        std::optional<std::pair<uint32_t, uint32_t>> viewportMousePosition;
        ImVec2 mousePos = ImGui::GetMousePos();
        if (mousePos.x >= cursorPos.x && mousePos.x < cursorPos.x + contentRegionAvai.x
            && mousePos.y >= cursorPos.y && mousePos.y < cursorPos.y + contentRegionAvai.y)
        {
            const float localX = mousePos.x - cursorPos.x;
            const float localY = mousePos.y - cursorPos.y;
            const uint32_t pixelX = std::min(static_cast<uint32_t>(localX / contentRegionAvai.x * static_cast<float>(newWidth)), newWidth - 1);
            const uint32_t pixelY = std::min(static_cast<uint32_t>(localY / contentRegionAvai.y * static_cast<float>(newHeight)), newHeight - 1);
            viewportMousePosition = {pixelX, pixelY};
        }

        if (newWidth != m_viewportSize.first || newHeight != m_viewportSize.second) {
            m_viewportSize = {newWidth, newHeight};
        }

        bool sceneDropped = false;
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("scene_dnd"); payload && payload->IsDelivery() && m_game.has_value() == false)
            {
                std::size_t sceneIndex = 0;
                assert(payload->DataSize == static_cast<int>(sizeof(sceneIndex)));
                std::memcpy(&sceneIndex, payload->Data, sizeof(sceneIndex));
                assert(sceneIndex < m_scenes.size());
                // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
                insertScene(m_scenes[sceneIndex]);
                sceneDropped = true;
            }
            ImGui::EndDragDropTarget();
        }

        ui.selectionGizmo.cancelIfSelectionChanged(m_selectedEntities);
        bool transformGizmoHovered = false;
        bool toolbarHovered = false;
        if (m_game.has_value() == false) {
            const bool popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
            const bool dragging = ImGuizmo::IsUsingAny() || ImGuizmo::IsUsingViewManipulate();
            const float toolbarInset = Theme::viewportToolbarInset;
            const bool toolbarBesideCube = contentRegionAvai.x >= viewportToolbarSize().x + VIEW_MANIPULATE_SIZE + VIEW_MANIPULATE_PADDING + toolbarInset*2;
            const ImVec2 toolbarTopRight(
                cursorPos.x+contentRegionAvai.x-toolbarInset-(toolbarBesideCube ? VIEW_MANIPULATE_SIZE+VIEW_MANIPULATE_PADDING : 0),
                cursorPos.y+toolbarInset+(toolbarBesideCube ? 0 : VIEW_MANIPULATE_SIZE+VIEW_MANIPULATE_PADDING));
            toolbarHovered = renderViewportToolbar(ui.gizmoSettings, toolbarTopRight, dragging, m_selectedEntities.size() > 1);
            // The floating toolbar already owns its mouse input; hovering it need not grey the axes.
            ImGuizmo::Enable(dragging || !popupOpen);
            float aspectRatio = static_cast<float>(newWidth) / static_cast<float>(newHeight);
            glm::mat4x4 viewMatrix = m_editorCamera.viewMatrix();
            glm::mat4x4 projectionMatrix = m_editorCamera.projectionMatrix(aspectRatio);
            ImGuizmo::SetDrawlist();

            auto selectedEntity = m_selectedEntities.size() == 1
                ? std::optional{GE::Entity{&registry, *m_selectedEntities.begin()}}
                : std::nullopt;
            if (selectedEntity && selectedEntity->has<GE::TransformComponent>()) {
                GE::TransformComponent& transformComponent = selectedEntity->get<GE::TransformComponent>();
                constexpr std::array<ImGuizmo::OPERATION, 3> operations = {ImGuizmo::TRANSLATE, ImGuizmo::ROTATE, ImGuizmo::SCALE};
                const auto operation = operations.at(static_cast<int>(ui.gizmoSettings.tool));
                const auto mode = ui.gizmoSettings.space == GizmoSpace::world ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
                if (ImGuizmo::Manipulate(glm::value_ptr(viewMatrix), glm::value_ptr(projectionMatrix), operation, mode, glm::value_ptr(transformComponent.worldTransform))) {
                    glm::mat4x4 localTransform = transformComponent.worldTransform;
                    auto parent = selectedEntity->parent();
                    if (parent.has_value() && parent->has<GE::TransformComponent>())
                        localTransform = glm::inverse(parent->worldTransform()) * transformComponent.worldTransform;
                    [[maybe_unused]] glm::vec3 skew;
                    [[maybe_unused]] glm::vec4 perspective;
                    glm::decompose(localTransform, transformComponent.scale, transformComponent.rotation, transformComponent.position, skew, perspective);
                    selectedEntity->updateTransformHierarchy();
                }
                transformGizmoHovered = ImGuizmo::IsOver();
            }
            else if (m_selectedEntities.size() > 1) {
                transformGizmoHovered = ui.selectionGizmo.render(viewMatrix, projectionMatrix, registry, m_selectedEntities, ui.gizmoSettings.tool);
                selectionGizmoRendered = true;
            }

            const ImVec2 viewManipulatePosition(
                cursorPos.x + std::max(0.0f, contentRegionAvai.x - VIEW_MANIPULATE_SIZE - VIEW_MANIPULATE_PADDING),
                cursorPos.y + VIEW_MANIPULATE_PADDING
            );
            const ImVec2 viewManipulateSize(VIEW_MANIPULATE_SIZE, VIEW_MANIPULATE_SIZE);
            ImGuizmo::ViewManipulate(
                glm::value_ptr(viewMatrix),
                VIEW_MANIPULATE_ORBIT_DISTANCE,
                viewManipulatePosition,
                viewManipulateSize,
                ImGui::ColorConvertFloat4ToU32(Theme::orientationBackground)
            );
            if (ImGuizmo::IsUsingViewManipulate()) {
                m_editorCamera.setViewMatrix(viewMatrix);
            }
        }

        if (viewportMousePosition && viewportImageClicked && m_game.has_value() == false && !toolbarHovered && !sceneDropped && !selectAll
            && !transformGizmoHovered
            && ImGuizmo::IsUsingAny() == false
            && ImGuizmo::IsUsingViewManipulate() == false
            && ImGuizmo::IsViewManipulateHovered() == false)
        {
            m_viewportReadbackRequest = ViewportReadbackRequest{*viewportMousePosition, toggleSelectionModifier()};
        }
    }
    ImGui::End();
    if (!selectionGizmoRendered)
        ui.selectionGizmo.cancel();

    if (ImGui::Begin("Scene graph"))
    {
        if (selectAllShortcut())
            selectAllEntities();
        if (auto scene = renderSceneGraph(m_editorRootScene, m_selectedEntities, assetManager(), ui.sceneGraph))
            m_scenes.push_back(std::move(*scene));
    }
    ImGui::End();

    if (ImGui::Begin("Scenes"))
    {
        ZoneScopedN("ImGuiWindow(Scenes)");
        if (m_scenes.empty())
            ImGui::TextDisabled("No reusable scenes");
        ImGui::BeginDisabled(m_game.has_value());
        std::optional<int> sceneToDelete;
        bool openRename = false;
        browserGrid(static_cast<int>(m_scenes.size()), [&](int index) {
            const auto sceneIndex = static_cast<std::size_t>(index);
            const auto& scene = m_scenes.at(sceneIndex);
            ImGui::PushID(index);
            browserTile(Icons::scene);
            if (ImGui::BeginPopupContextItem("scene_actions")) {
                if (ImGui::MenuItem("Use as root"))
                    setRootScene(scene.snapshot());
                if (ImGui::MenuItem("Rename")) {
                    ui.sceneToRename = sceneIndex;
                    ui.sceneNameBuffer.assign(scene.name().begin(), scene.name().end());
                    ui.sceneNameBuffer.push_back('\0');
                    openRename = true;
                }
                if (ImGui::MenuItem("Delete", nullptr, false, ImGui::GetDragDropPayload() == nullptr))
                    sceneToDelete = index;
                ImGui::EndPopup();
            }
            else if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("scene_dnd", &sceneIndex, sizeof(sceneIndex));
                ImGui::TextUnformatted(scene.name().c_str());
                ImGui::EndDragDropSource();
            }
            else {
                ImGui::SetItemTooltip("%s", scene.name().c_str());
            }
            browserTileLabel(scene.name());
            ImGui::PopID();
        });
        if (sceneToDelete)
            m_scenes.erase(m_scenes.begin() + *sceneToDelete);
        ImGui::EndDisabled();
        if (openRename)
            ImGui::OpenPopup("Rename scene");
    }
    if (ImGui::BeginPopupModal("Rename scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ui.sceneToRename) {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            auto& name = ui.sceneNameBuffer;
            const bool confirmed = ImGui::InputText("Name", name.data(), name.size(),
                ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize,
                resizeTextInputBuffer, &name);
            const bool validName = std::ranges::any_of(std::string_view(name.data()), [](unsigned char c) { return !std::isspace(c); });
            ImGui::BeginDisabled(!validName);
            const bool rename = ImGui::Button("Rename");
            ImGui::EndDisabled();
            ImGui::SameLine();
            const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
            if (validName && (rename || confirmed)) {
                m_scenes[*ui.sceneToRename].setName(name.data());
                ui.sceneToRename.reset();
            }
            if (cancel)
                ui.sceneToRename.reset();
        }
        if (!ui.sceneToRename)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    const ImGuiID scenesDock = ImGui::GetWindowDockID();
    ImGui::End();

    if (scenesDock != 0)
        ImGui::SetNextWindowDockID(scenesDock, ImGuiCond_FirstUseEver);
    else
        ImGui::SetNextWindowSize(ImVec2(360.0f, 240.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Assets"))
        renderAssetBrowser(assetRegistry(), ui.assetBrowser);
    ImGui::End();

    if (ui.assetManagerWindowOpen)
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowSize(ImVec2(viewport->Size.x * 0.65f, viewport->Size.y * 0.45f), ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Asset manager", &ui.assetManagerWindowOpen))
            renderAssetManagerDebugWindow(assetRegistry(), assetManager());
        ImGui::End();
    }

    if (ImGui::Begin("Entity inspector"))
    {
        ZoneScopedN("EntityInspectorWindow");
        if (m_selectedEntities.empty())
            ImGui::TextUnformatted("No entity selected");
        else if (m_selectedEntities.size() > 1)
            ImGui::Text("%zu entities selected", m_selectedEntities.size());
        else
        {
            renderComponentInspector(GE::Entity{&registry, *m_selectedEntities.begin()}, assetRegistry(), assetManager(),
                m_scriptLibrary.has_value() ? &m_scriptLibrary.value() : nullptr, ui.componentInspector);
        }
    }
    ImGui::End();

    if (ui.projectPropertiesOpen)
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImVec2 windowSize(viewport->Size.x * 0.42f, viewport->Size.y * 0.70f);
        ImGui::SetNextWindowPos(
            ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f),
            ImGuiCond_Appearing,
            ImVec2(0.5f, 0.5f)
        );
        ImGui::SetNextWindowSize(windowSize, ImGuiCond_Appearing);

        if (ImGui::Begin("Project properties", &ui.projectPropertiesOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)
            && ui.projectPropertiesOpen)
        {
            EditableProjectProperties properties{
                .projectName = m_projectName,
                .projectPath = m_projectFilePath,
                .scriptLibPath = m_scriptLibPath,
                .inputs = m_gameInputs
            };
            ui.projectPropertiesOpen = renderPropertiesWindow(properties);
        }
        ImGui::End();
    }

    ImGui::Render();
}

}
