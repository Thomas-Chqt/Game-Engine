#include "imgui_render.hpp"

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
    ImGui::TableSetupColumn("Leases");
    ImGui::TableSetupColumn("State");
    ImGui::TableHeadersRow();

    for (GE::AssetID id : registry.ids()) {
        const auto* record = registry.find(id);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(uuids::to_string(id).c_str());
        ImGui::TableSetColumnIndex(1);
        strBuff<32>(record->typeName(), [](const char* type) { ImGui::TextUnformatted(type); });
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(record->name.c_str());
        ImGui::TableSetColumnIndex(3);
        ImGui::Text("%zu", manager.leaseCount(id));
        ImGui::TableSetColumnIndex(4);
        ImGui::TextUnformatted(manager.isLoaded(id) ? "Loaded" : "Unloaded");
    }

    ImGui::EndTable();
}

}
