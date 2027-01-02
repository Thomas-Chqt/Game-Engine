#include "viewport_toolbar.hpp"
#include "EditorTheme.hpp"
#include "icons.hpp"

#include <array>

namespace GE_Editor
{
namespace
{
bool selectedButton(const char* id, bool selected, ImVec2 size)
{
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? Theme::viewportToolSelected : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::viewportToolHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::viewportToolSelected);
    const bool pressed = ImGui::Button(id, size);
    ImGui::PopStyleColor(3);
    return pressed;
}

bool beginFloatingToolbar(const char* id, ImVec2 position, ImVec2 size, ImVec2 pivot)
{
    const float gap = Theme::viewportToolSpacing;
    // A child stays above the viewport image when the undocked viewport gains focus.
    ImGui::SetNextWindowPos(position, ImGuiCond_Always, pivot);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, Theme::borderSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, Theme::viewportToolbarPadding);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, Theme::viewportToolbarRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, Theme::viewportToolButtonRounding);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::viewportToolbarBackground);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::viewportToolbarBorder);
    return ImGui::BeginChild(id, size, ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus
        | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollWithMouse);
}

void endFloatingToolbar(ImVec2 cursor)
{
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(5);
    // Restore the image's layout without adding another row of spacing.
    ImGui::SetCursorScreenPos(ImVec2(cursor.x, cursor.y - ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0, 0));
}

bool playbackButton(const char* id, const char* tooltip, Icons::RenderFunction icon, bool enabled)
{
    constexpr float size = Theme::viewportToolButtonSize;
    ImGui::BeginDisabled(!enabled);
    const bool pressed = selectedButton(id, false, ImVec2(size, size));
    const auto min = ImGui::GetItemRectMin();
    icon(ImVec2(min.x + size * 0.5f, min.y + size * 0.5f), Theme::viewportToolIconSize,
        ImGui::GetColorU32(Theme::viewportToolText), Theme::smallIconStroke);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", tooltip);
    ImGui::EndDisabled();
    return pressed;
}
} // namespace

ImVec2 viewportToolbarSize()
{
    return {
        Theme::viewportToolButtonSize*4 + Theme::viewportToolSpacing*4 + 1 + Theme::viewportToolbarPadding.x*2,
        Theme::viewportToolButtonSize + Theme::viewportToolbarPadding.y*2
    };
}

bool renderViewportToolbar(GizmoSettings& settings, ImVec2 topRight, bool dragging, bool multipleSelection)
{
    const float button = Theme::viewportToolButtonSize;
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    bool hovered = false;
    if (beginFloatingToolbar("##Viewport tools", topRight, viewportToolbarSize(), ImVec2(1, 0))) {
        hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        ImGui::BeginDisabled(dragging);
        constexpr std::array<const char*, 3> names = {"Move", "Rotate", "Scale"};
        constexpr std::array<Icons::RenderFunction, 3> icons = {Icons::move, Icons::rotate, Icons::scale};
        for (int i=0; i<3; ++i) {
            if (i) ImGui::SameLine();
            const auto tool = static_cast<GizmoTool>(i);
            ImGui::PushID(i);
            if (selectedButton("##tool", settings.tool == tool, ImVec2(button, button))) settings.tool = tool;
            const auto min = ImGui::GetItemRectMin();
            icons.at(i)(ImVec2(min.x+button*.5f, min.y+button*.5f), Theme::viewportToolIconSize,
                ImGui::GetColorU32(Theme::viewportToolText), Theme::smallIconStroke);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s", names.at(i));
            ImGui::PopID();
        }
        ImGui::SameLine();
        const auto separator = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(separator, ImVec2(separator.x, separator.y+button),
            ImGui::GetColorU32(Theme::viewportToolbarBorder));
        ImGui::Dummy(ImVec2(1, button));
        ImGui::SameLine();
        const bool scale = settings.tool == GizmoTool::scale;
        const bool world = multipleSelection || (!scale && settings.space == GizmoSpace::world);
        ImGui::BeginDisabled(scale || multipleSelection);
        if (selectedButton("##space", world, ImVec2(button, button)))
            settings.space = world ? GizmoSpace::local : GizmoSpace::world;
        const auto min = ImGui::GetItemRectMin();
        (world ? Icons::world : Icons::axes)(ImVec2(min.x+button*.5f, min.y+button*.5f), Theme::viewportToolIconSize,
            ImGui::GetColorU32(Theme::viewportToolText), Theme::smallIconStroke);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort)) {
            if (multipleSelection) ImGui::SetTooltip("Multiple selections use world axes.");
            else if (scale) ImGui::SetTooltip("Scale uses local axes.");
            else ImGui::SetTooltip("%s space\nClick to use %s axes", world ? "World" : "Local", world ? "local" : "world");
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
    }
    endFloatingToolbar(cursor);
    return hovered;
}

ImVec2 viewportPlaybackSize()
{
    return {
        Theme::viewportToolButtonSize * 2 + Theme::viewportToolSpacing + Theme::viewportToolbarPadding.x * 2,
        Theme::viewportToolButtonSize + Theme::viewportToolbarPadding.y * 2
    };
}

ViewportPlayback renderViewportPlayback(ImVec2 topCenter, bool canStart, bool playing)
{
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ViewportPlayback result;
    if (beginFloatingToolbar("##Viewport playback", topCenter, viewportPlaybackSize(), ImVec2(0.5f, 0))) {
        result.hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        result.start = playbackButton("##start", "Start", Icons::play, canStart);
        ImGui::SameLine();
        result.stop = playbackButton("##stop", "Stop", Icons::stop, playing);
    }
    endFloatingToolbar(cursor);
    return result;
}
} // namespace GE_Editor
