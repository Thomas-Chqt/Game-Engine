#include "Game-Engine/Components.hpp"
#include "imgui.h"
#include "imgui_render.hpp"

#include "Game-Engine/Entity.hpp"
#include "Game-Engine/Scene.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <optional>
#include <ranges>
#include <vector>

namespace GE_Editor
{

namespace
{

void reparentKeepingWorldTransform(GE::Entity& entity, std::optional<GE::Entity> newParent)
{
    assert(entity.has<GE::TransformComponent>());

    const glm::mat4 worldTransform = entity.worldTransform();

    if (auto currentParent = entity.parent())
        currentParent->removeChild(entity);
    if (newParent)
        newParent->addChild(entity);

    const glm::mat4 parentWorldTransform = newParent && newParent->has<GE::TransformComponent>()
        ? newParent->worldTransform()
        : glm::mat4(1.0f);
    const glm::mat4 localTransform = glm::inverse(parentWorldTransform) * worldTransform;

    GE::TransformComponent& transform = entity.get<GE::TransformComponent>();
    [[maybe_unused]] glm::vec3 skew;
    [[maybe_unused]] glm::vec4 perspective;
    [[maybe_unused]] const bool decomposed = glm::decompose(
        localTransform,
        transform.scale,
        transform.rotation,
        transform.position,
        skew,
        perspective
    );
    assert(decomposed);

    entity.updateTransformHierarchy();
}

bool sceneGrapRow(GE::Entity& entity, GE::Scene& scene, std::optional<GE::Entity>& selectedEntity, std::optional<SceneDrop>& sceneDrop)
{
    ZoneScoped;
    bool node_open = false;
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;

    if (selectedEntity == entity)
        flags |= ImGuiTreeNodeFlags_Selected;

    const std::string name = entity.has<GE::NameComponent>() ? entity.get<GE::NameComponent>().name : uuids::to_string(entity.entityId);
    if (entity.hasChild())
        node_open = ImGui::TreeNodeEx(uuids::to_string(entity.entityId).c_str(), flags, "%s", name.c_str()); // NOLINT
    else
    {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        ImGui::TreeNodeEx(uuids::to_string(entity.entityId).c_str(), flags, "%s", name.c_str()); // NOLINT
    }

    if (ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload("dnd_entity", &entity, sizeof(GE::Entity));
        ImGui::TextUnformatted(name.c_str());
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("dnd_entity"); payload && payload->IsDelivery())
        {
            assert(payload->DataSize == sizeof(GE::Entity));
            GE::Entity& droped = *reinterpret_cast<GE::Entity*>(payload->Data); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            if (droped != entity && droped.isParentOf(entity) == false)
                reparentKeepingWorldTransform(droped, entity);
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("scene_dnd"); payload && payload->IsDelivery()) {
            assert(payload->DataSize > 0);
            sceneDrop = SceneDrop{std::string(static_cast<const char*>(payload->Data), payload->DataSize - 1), entity.entityId};
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::IsItemClicked())
        selectedEntity = entity;

    if (ImGui::BeginPopupContextItem())
    {
        bool destroyed = false;
        std::vector<MenuItem> items = {
            {"Delete", [&] {
                if (selectedEntity && entity == *selectedEntity)
                    selectedEntity = std::nullopt;
                if (scene.activeCamera() == entity)
                    scene.setActiveCamera(std::nullopt);
                entity.destroy();
                destroyed = true;
            }},
        };
        if (entity.hasChild()) {
            items.emplace_back("Delete all", [&] {
                auto cascadeDestroy = [&selectedEntity, &scene](this auto&& self, GE::Entity entity) -> void {
                    for (auto& child : entity.children())
                        self(child);
                    if (selectedEntity && entity == *selectedEntity)
                        selectedEntity = std::nullopt;
                    if (scene.activeCamera() == entity)
                        scene.setActiveCamera(std::nullopt);
                    entity.destroy();
                };
                cascadeDestroy(entity);
                destroyed = true;
            });
        }

        menuFromPath(items);

        ImGui::EndPopup();

        if (destroyed)
            return node_open;
    }

    if (node_open && entity.hasChild())
    {
        for (auto& child : entity.children()) {
            if (sceneGrapRow(child, scene, selectedEntity, sceneDrop))
                ImGui::TreePop();
        }
    }

    return node_open;
}

} // namespace

std::optional<SceneDrop> renderSceneGraph(GE::Scene& editedScene, std::optional<GE::Entity>& selectedEntity, GE::AssetManager& assetManager)
{
    ZoneScoped;
    std::optional<SceneDrop> sceneDrop;
    if (ImGui::BeginChild("scene_graph_child"))
    {
        TracyCZoneN(TracyCZoneN_a, "build_root_entities", true);
        std::vector<GE::Entity> rootEntities = editedScene.ecsRegistry()
            | std::views::transform([&](GE::EntityID id) { return GE::Entity{&editedScene.ecsRegistry(), id}; })
            | std::views::filter([](const GE::Entity& entity) { return !entity.parent(); })
            | std::ranges::to<std::vector>();
        TracyCZoneEnd(TracyCZoneN_a);

        TracyCZoneN(TracyCZoneN_b, "render_graph_rows", true);
        for (auto entity : rootEntities) {
            if (sceneGrapRow(entity, editedScene, selectedEntity, sceneDrop))
                ImGui::TreePop();
        }
        TracyCZoneEnd(TracyCZoneN_b);

        if (ImGui::BeginPopupContextWindow("scene_graph_context", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            menuFromPath(std::to_array<MenuItem>({
                {"Add/Cube", [&] {
                    GE::Entity newEntity = editedScene.newEntity("cube");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::MeshComponent>(GE::AssetHandle{GE::BUILT_IN_CUBE_ID, assetManager.load(GE::BUILT_IN_CUBE_ID)});
                    selectedEntity = newEntity;
                }},
                {"Add/Light", [&] {
                    GE::Entity newEntity = editedScene.newEntity("light");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::LightComponent>();
                    selectedEntity = newEntity;
                }},
                {"Add/Camera", [&] {
                    GE::Entity newEntity = editedScene.newEntity("camera");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::CameraComponent>();
                    selectedEntity = newEntity;
                }}
            }));
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("dnd_entity"); payload && payload->IsDelivery()) {
            assert(payload->DataSize == sizeof(GE::Entity));
            GE::Entity& droped = *reinterpret_cast<GE::Entity*>(payload->Data); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            if (droped.parent())
                reparentKeepingWorldTransform(droped, std::nullopt);
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("scene_dnd"); payload && payload->IsDelivery()) {
            assert(payload->DataSize > 0);
            sceneDrop = SceneDrop{std::string(static_cast<const char*>(payload->Data), payload->DataSize - 1), std::nullopt};
        }
        ImGui::EndDragDropTarget();
    }
    return sceneDrop;
}

}
