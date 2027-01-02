#include "browser_grid.hpp"
#include "imgui_render.hpp"
#include "ui_state.hpp"

#include <Game-Engine/AssetID.hpp>
#include <Game-Engine/AssetRecord.hpp>
#include <Game-Engine/AssetRegistry.hpp>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace GE_Editor
{

void renderAssetBrowser(const GE::AssetRegistry& registry, AssetBrowserState& state)
{
    using TypeFilter = std::pair<std::optional<GE::AssetType>, const char*>;
    constexpr std::array<TypeFilter, 4> typeFilters{{
        {std::nullopt, "All types"},
        {GE::AssetType::mesh, "Meshes"},
        {GE::AssetType::material, "Materials"},
        {GE::AssetType::texture, "Textures"}
    }};
    const auto current = std::ranges::find(typeFilters, state.type, &TypeFilter::first);
    const float filterWidth = ImGui::CalcTextSize("Materials").x + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2;
    const bool controlsFitOnOneLine = ImGui::GetContentRegionAvail().x >= 2 * filterWidth + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(controlsFitOnOneLine ? -filterWidth - ImGui::GetStyle().ItemSpacing.x : -FLT_MIN);
    if (ImGui::InputTextWithHint("##asset_search", "Search assets...", state.search.InputBuf, sizeof(state.search.InputBuf)))
        state.search.Build();

    if (controlsFitOnOneLine)
        ImGui::SameLine();
    ImGui::SetNextItemWidth(controlsFitOnOneLine ? filterWidth : -FLT_MIN);
    if (ImGui::BeginCombo("##asset_type", current->second)) {
        for (const auto& [type, label] : typeFilters) {
            const bool selected = state.type == type;
            if (ImGui::Selectable(label, selected))
                state.type = type;
            if (selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    std::vector<const GE::AssetRecordBase*> records;
    records.reserve(registry.records().size());
    for (const auto& [id, record] : registry.records()) {
        if (GE::isBuiltInAsset(id))
            continue;
        if ((!state.type || record->type() == *state.type) && state.search.PassFilter(record->assetName().c_str()))
            records.push_back(record.get());
    }
    if (records.empty()) {
        ImGui::TextDisabled("No matching assets");
        return;
    }
    std::ranges::sort(records, {}, &GE::AssetRecordBase::assetName);

    if (ImGui::BeginChild("asset_tiles")) {
        browserGrid(static_cast<int>(records.size()), [&](int index) {
            const auto& record = *records.at(static_cast<std::size_t>(index));
            const auto icon = [](GE::AssetType type) -> Icons::RenderFunction {
                switch (type) {
                    case GE::AssetType::mesh: return Icons::mesh;
                    case GE::AssetType::material: return Icons::material;
                    case GE::AssetType::texture: return Icons::texture;
                }
                std::unreachable();
            }(record.type());
            ImGui::PushID(&record);
            browserTile(icon);
            const auto type = record.typeName();
            ImGui::SetItemTooltip("%s\n%.*s", record.assetName().c_str(), static_cast<int>(type.size()), type.data());
            browserTileLabel(record.assetName());
            ImGui::PopID();
        });
    }
    ImGui::EndChild();
}

}
