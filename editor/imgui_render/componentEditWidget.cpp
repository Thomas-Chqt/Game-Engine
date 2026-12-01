#include "Game-Engine/Components.hpp"
#include "imgui_render.hpp"
#include "EditorTheme.hpp"

#include <glm/gtc/quaternion.hpp>

#include <imgui.h>

#include <algorithm>
#include <initializer_list>
#include <string>

namespace GE_Editor
{

namespace
{

float labelColumnWidth(std::initializer_list<const char*> labels)
{
    float width = Theme::componentLabelWidth;
    for (const char* label : labels)
        width = std::max(width, ImGui::CalcTextSize(label, nullptr, true).x);
    return width;
}

void fieldLabel(const char* label, float labelWidth, float minimumControlWidth = Theme::componentAxisMinWidth)
{
    const float available = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float labelX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(labelX + available);
    ImGui::TextUnformatted(label);
    ImGui::PopTextWrapPos();
    if (available >= labelWidth + gap + minimumControlWidth)
        ImGui::SameLine(labelX + labelWidth + gap);
    ImGui::SetNextItemWidth(-FLT_MIN);
}

bool transformVector(const char* label, float labelWidth, glm::vec3& value, float speed, float minimum, float maximum)
{
    ImGui::PushID(label);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    fieldLabel(label, labelWidth, Theme::componentAxisMinWidth*3 + gap*2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) && std::string_view(label).starts_with("Rotation"))
        ImGui::SetTooltip("Rotation in degrees");
    const float width = (ImGui::GetContentRegionAvail().x - gap*2) / 3.0f;
    const std::array<const char*, 3> formats = {"X %.3f", "Y %.3f", "Z %.3f"};
    bool changed = false;
    for (int axis = 0; axis < 3; ++axis) {
        if (axis)
            ImGui::SameLine();
        ImGui::PushID(axis);
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, Theme::axes.at(axis));
        ImGui::SetNextItemWidth(width);
        changed |= ImGui::DragFloat("##value", &value[axis], speed, minimum, maximum, formats.at(axis));
        const auto min = ImGui::GetItemRectMin();
        const auto max = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x, max.y), max, ImGui::ColorConvertFloat4ToU32(Theme::axes.at(axis)), Theme::axisLineWidth);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s axis - drag to adjust", axis == 0 ? "X" : axis == 1 ? "Y" : "Z"); // NOLINT
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}

} // namespace

template<>
void componentEditWidget<GE::TransformComponent>(GE::Entity entity, [[maybe_unused]] GE::AssetManager&, [[maybe_unused]] const GE::ScriptLibrary*)
{
    auto& transform = entity.get<GE::TransformComponent>();
    const float labelWidth = labelColumnWidth({"Position", "Rotation°", "Scale"});
    bool changed = transformVector("Position", labelWidth, transform.position, 0.01f, -1000.0f, 1000.0f);
    glm::vec3 degrees = glm::degrees(glm::eulerAngles(transform.rotation));
    if (transformVector("Rotation°", labelWidth, degrees, 0.1f, -360.0f, 360.0f)) {
        transform.rotation = glm::normalize(glm::quat(glm::radians(degrees)));
        changed = true;
    }
    changed |= transformVector("Scale", labelWidth, transform.scale, 0.01f, 0.0f, 10.0f);
    if (changed) entity.updateTransformHierarchy();
}

template<>
void componentEditWidget<GE::CameraComponent>(GE::Entity entity, [[maybe_unused]] GE::AssetManager&, [[maybe_unused]] const GE::ScriptLibrary*)
{
    const float labelWidth = labelColumnWidth({"Field of view", "Near clip", "Far clip"});
    auto& camera = entity.get<GE::CameraComponent>();
    float fov = glm::degrees(camera.fov);
    fieldLabel("Field of view", labelWidth);
    if (ImGui::DragFloat("##CameraComponent_fov", &fov, 0.1f, 1.0f, 179.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp))
        camera.fov = glm::radians(fov);
    fieldLabel("Near clip", labelWidth);
    ImGui::DragFloat("##CameraComponent_zNear", &camera.zNear, 0.01f, 0.001f, camera.zFar - 0.001f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    fieldLabel("Far clip", labelWidth);
    ImGui::DragFloat("##CameraComponent_zFar", &camera.zFar, 0.1f, camera.zNear + 0.001f, 10000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
}

template<>
void componentEditWidget<GE::LightComponent>(GE::Entity entity, [[maybe_unused]] GE::AssetManager&, [[maybe_unused]] const GE::ScriptLibrary*)
{
    const float labelWidth = labelColumnWidth({"Type", "Color", "Intensity", "Attenuation"});
    auto typeToStr = [](const GE::LightComponent::Type& type){
        switch (type) {
            case GE::LightComponent::Type::directional: return "Directional";
            case GE::LightComponent::Type::point: return "Point";
        }
        std::unreachable();
    };

    GE::LightComponent& lightComponent = entity.get<GE::LightComponent>();
    fieldLabel("Type", labelWidth);
    if (ImGui::BeginCombo("##LightComponent_type", typeToStr(lightComponent.type)))
    {
        for (auto& type : {GE::LightComponent::Type::directional, GE::LightComponent::Type::point})
        {
            const bool is_selected = (lightComponent.type == type);
            if (ImGui::Selectable(typeToStr(type), is_selected))
                lightComponent.type = type;
            if (is_selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    fieldLabel("Color", labelWidth);
    floatBuff<3>(lightComponent.color, [&](float* buff){
        if (ImGui::ColorEdit3("##LightComponent_color", buff))
            lightComponent.color = glm::vec3{buff[0], buff[1], buff[2]};
    });
    fieldLabel("Intensity", labelWidth);
    ImGui::DragFloat("##LightComponent_intensity", &lightComponent.intentsity, 0.01, 0.0f, 1.0f);
    if (lightComponent.type == GE::LightComponent::Type::point) {
        fieldLabel("Attenuation", labelWidth);
        ImGui::DragFloat("##LightComponent_attenuation", &lightComponent.attenuation, 0.01, 0.0f, 1.0f);
    }
}

template<>
void componentEditWidget<GE::ScriptComponent>(GE::Entity entity, [[maybe_unused]] GE::AssetManager&, [[maybe_unused]] const GE::ScriptLibrary* scriptLibrary)
{
    if (scriptLibrary == nullptr) {
        ImGui::TextDisabled("No script library loaded");
        return;
    }

    GE::ScriptComponent& scriptComponent = entity.get<GE::ScriptComponent>();
    float labelWidth = labelColumnWidth({"Script"});
    for (const auto& [name, value] : scriptComponent.parameters)
        labelWidth = std::max(labelWidth, labelColumnWidth({name.c_str()}));
    const char* previewValue = scriptComponent.name.empty() ? "none" : scriptComponent.name.c_str();
    fieldLabel("Script", labelWidth);
    if (ImGui::BeginCombo("##ScriptComponent_name", previewValue))
    {
        for (const std::string& scriptName : scriptLibrary->listScriptNames())
        {
            const bool isSelected = scriptComponent.name == scriptName;
            if (ImGui::Selectable(scriptName.c_str(), isSelected))
            {
                scriptComponent.name = scriptName;
                scriptComponent.parameters.clear();
                for (const std::string& parameterName : scriptLibrary->listScriptParameterNames(scriptName))
                {
                    scriptComponent.parameters.emplace_back(parameterName, scriptLibrary->getScriptDefaultParameterValue(scriptName, parameterName));
                }
            }
            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    for (auto& [name, vScriptValue] : scriptComponent.parameters)
    {
        ImGui::PushID(name.c_str());
        fieldLabel(name.c_str(), labelWidth);
        std::visit([&]<typename T>(T& value)
        {
            if constexpr (std::is_same_v<T, bool>) {
                ImGui::Checkbox("##value", &value);
            }
            else if constexpr (std::is_same_v<T, int64_t>) {
                int64_t value64 = value;
                if (ImGui::DragScalar("##value", ImGuiDataType_S64, &value64))
                    value = value64;
            }
            else if constexpr (std::is_same_v<T, float>) {
                float fValue = value;
                if (ImGui::DragFloat("##value", &fValue, 0.01f))
                    value = fValue;
            }
            else if constexpr (std::is_same_v<T, glm::vec2>) {
                floatBuff<2>(value, [&](float* buff){
                    if (ImGui::DragFloat2("##value", buff, 0.01f))
                        value = glm::vec2{buff[0], buff[1]};
                });
            }
            else if constexpr (std::is_same_v<T, glm::vec3>) {
                floatBuff<3>(value, [&](float* buff){
                    if (ImGui::DragFloat3("##value", buff, 0.01f))
                        value = glm::vec3{buff[0], buff[1], buff[2]};
                });
            }
            else if constexpr (std::is_same_v<T, std::string>) {
                strBuff<256>(value, [&](char* buff){
                    if (ImGui::InputText("##value", buff, 256))
                        value = std::string(buff);
                });
            }
        }, vScriptValue);
        ImGui::PopID();
    }
}

template<>
void componentEditWidget<GE::MeshComponent>(GE::Entity entity, [[maybe_unused]] GE::AssetManager& assetManager, [[maybe_unused]] const GE::ScriptLibrary*)
{
    GE::MeshComponent& mesh = entity.get<GE::MeshComponent>();

    fieldLabel("Mesh", labelColumnWidth({"Mesh"}));
    if (ImGui::BeginCombo("##RegistredMesh", assetManager.assetName(mesh).data())) // NOLINT(bugprone-suspicious-stringview-data-usage)
    {
        for (const GE::AssetID& assetId : assetManager.assetIds() | std::views::filter([&](const GE::AssetID& id) { return assetManager.assetTypeIs<GE::Mesh>(id); }))
        {
            const bool is_selected = (assetId == mesh.id);
            if (ImGui::Selectable(assetManager.assetName(assetId).data(), is_selected)) { // NOLINT(bugprone-suspicious-stringview-data-usage)
                assetManager.unloadAsset(mesh.id);
                mesh.id = assetId;
                assetManager.loadAsset(mesh.id);
            }
            if (is_selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("resource_dnd"); payload && payload->IsDelivery())
        {
            assert(payload->DataSize > 0);
            std::filesystem::path path = std::string_view(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize - 1));
            GE::AssetID id = assetManager.registerAsset<GE::Mesh>(path.stem().string(), path);
            if (mesh.id != id)
            {
                assetManager.unloadAsset(mesh.id);
                mesh.id = id;
                assetManager.loadAsset(mesh.id);
            }
        }
        ImGui::EndDragDropTarget();
    }
}

}
