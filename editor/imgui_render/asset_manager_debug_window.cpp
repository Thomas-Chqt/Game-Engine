#include "imgui_render.hpp"

#include <Game-Engine/AssetRecord.hpp>
#include <imgui.h>

namespace GE_Editor
{

void renderAssetManagerDebugWindow(const GE::AssetRegistry& registry, const GE::AssetManager& manager)
{
    if (!ImGui::BeginTable("asset_manager_records", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        return;

    ImGui::TableSetupColumn("ID");
    ImGui::TableSetupColumn("Type");
    ImGui::TableSetupColumn("Name");
    ImGui::TableSetupColumn("References");
    ImGui::TableSetupColumn("State");
    ImGui::TableHeadersRow();

    for (const auto& [id, record] : registry.records())
    {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(uuids::to_string(id).c_str());
        ImGui::TableSetColumnIndex(1);
        strBuff<32>(record->typeName(), [](const char* type) { ImGui::TextUnformatted(type); });
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(record->assetName().c_str());
        ImGui::TableSetColumnIndex(3);
        ImGui::Text("%u", manager.refCount(id));
        ImGui::TableSetColumnIndex(4);
        ImGui::TextUnformatted(manager.isLoaded(id) ? "Loaded" : "Unloaded");
    }

    ImGui::EndTable();
}

}
