#pragma once

#include "EditorTheme.hpp"
#include "icons.hpp"

#include <algorithm>
#include <string_view>

namespace GE_Editor
{

inline void browserTile(Icons::RenderFunction icon)
{
    constexpr float width = Theme::browserTileWidth;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, Theme::browserTileRounding);
    ImGui::Button("##tile", ImVec2(width, width));
    ImGui::PopStyleVar();

    const ImVec2 min = ImGui::GetItemRectMin();
    icon(ImVec2(min.x + width * 0.5f, min.y + width * 0.5f), Theme::browserIconSize,
        ImGui::GetColorU32(Theme::componentIconColor), Theme::browserIconStroke);
}

inline void browserTileLabel(std::string_view name)
{
    constexpr float width = Theme::browserTileWidth;
    const float labelHeight = 2 * ImGui::GetTextLineHeight();
    if (!name.empty()) {
        const float inset = ImGui::GetStyle().FramePadding.x;
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 textPos(min.x + inset, min.y);
        const float textWidth = width - 2 * inset;
        const ImVec4 clip(textPos.x, textPos.y, textPos.x + textWidth, textPos.y + labelHeight);
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(), textPos,
            ImGui::GetColorU32(ImGuiCol_Text), name.data(), name.data() + name.size(), textWidth, &clip);
    }
    ImGui::Dummy(ImVec2(width, labelHeight));
}

void browserGrid(int itemCount, auto&& drawTile)
{
    if (itemCount == 0)
        return;

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing)
        / (Theme::browserTileWidth + spacing)));
    ImGuiListClipper clipper;
    clipper.Begin(1 + (itemCount - 1) / columns);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int first = row * columns;
            const int end = first + std::min(columns, itemCount - first);
            for (int index = first; index < end; ++index) {
                if (index != first)
                    ImGui::SameLine();
                ImGui::BeginGroup();
                drawTile(index);
                ImGui::EndGroup();
            }
        }
    }
}

}
