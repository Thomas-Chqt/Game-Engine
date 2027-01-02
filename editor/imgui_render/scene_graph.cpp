#include "Game-Engine/Components.hpp"
#include "imgui.h"
#include "imgui_render.hpp"
#include "EditorTheme.hpp"
#include "ui_state.hpp"

#include "Game-Engine/Entity.hpp"
#include "Game-Engine/Scene.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <ranges>
#include <unordered_set>
#include <vector>

namespace GE_Editor
{

void SceneGraphState::commit()
{
    // Keep the previous name when an empty or whitespace-only edit is submitted.
    if (entity && entity->registry->isValidEntityID(entity->entityId) && std::ranges::any_of(std::string_view(buffer.data()), [](unsigned char c) { return !std::isspace(c); }))
        entity->get<GE::NameComponent>().name = buffer.data();
    entity.reset();
}

void SceneGraphState::begin(GE::Entity target)
{
    if (entity) commit();
    entity = target;
    buffer.assign(std::max<std::size_t>(256, target.name().size()+64), '\0');
    std::copy(target.name().begin(), target.name().end(), buffer.begin());
    focus = true;
}

namespace
{

void renameField(GE::Entity entity, SceneGraphState& rename, ImVec2 min, ImVec2 max)
{
    rename.rendered = true;
    const float labelX = min.x + ImGui::GetTreeNodeToLabelSpacing();
    // Share the tree row's line height and let InputText advance the cursor normally.
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(labelX, min.y));
    ImGui::PushID(uuids::to_string(entity.entityId).c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(Theme::hierarchyRenamePaddingX, 0));
    ImGui::SetNextItemWidth(std::max(1.0f, max.x-labelX));
    const bool firstFrame = rename.focus;
    if (firstFrame) { ImGui::SetKeyboardFocusHere(); rename.focus = false; }
    const bool confirmed = ImGui::InputText("##rename", rename.buffer.data(), rename.buffer.size(),
        ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize,
        resizeTextInputBuffer, &rename.buffer);
    if (confirmed || (!firstFrame && ImGui::IsItemDeactivated())) rename.commit();
    ImGui::PopStyleVar();
    ImGui::PopID();
}

glm::mat4 inheritedTransform(std::optional<GE::Entity> parent)
{
    while (parent && !parent->has<GE::TransformComponent>())
        parent = parent->parent();
    return parent ? parent->worldTransform() : glm::mat4(1.0f);
}

void restoreLocalTransform(GE::Entity entity, const glm::mat4& inverseParentTransform)
{
    if (!entity.has<GE::TransformComponent>()) {
        for (auto child = entity.firstChild(); child; child = child->nextChild())
            restoreLocalTransform(*child, inverseParentTransform);
        return;
    }

    auto& transform = entity.get<GE::TransformComponent>();
    glm::vec3 scale;
    glm::quat rotation;
    glm::vec3 position;
    glm::vec3 skew;
    glm::vec4 perspective;
    if (glm::decompose(inverseParentTransform * transform.worldTransform, scale, rotation, position, skew, perspective)) {
        transform.scale = scale;
        transform.rotation = rotation;
        transform.position = position;
    }
}

void reparentKeepingWorldTransform(GE::Entity& entity, std::optional<GE::Entity> newParent)
{
    auto currentParent = entity.parent();
    const auto oldParentTransform = inheritedTransform(currentParent);
    const auto newParentTransform = inheritedTransform(newParent);
    if (currentParent)
        currentParent->removeChild(entity);
    if (newParent)
        newParent->addChild(entity);

    if (oldParentTransform != newParentTransform)
        restoreLocalTransform(entity, glm::inverse(newParentTransform));
    entity.updateTransformHierarchy();
}

std::vector<GE::Entity> selectedRoots(GE::Scene& scene, const std::unordered_set<GE::EntityID>& selection)
{
    // Keep each selected subtree intact when its descendants are also selected.
    return selection
        | std::views::transform([&](GE::EntityID id) { return GE::Entity{&scene.ecsRegistry(), id}; })
        | std::views::filter([&](GE::Entity entity) {
            for (auto parent = entity.parent(); parent; parent = parent->parent()) {
                if (selection.contains(parent->entityId))
                    return false;
            }
            return true;
        }) | std::ranges::to<std::vector>();
}

GE::Scene createSceneFromSelection(const GE::Scene& source, const std::unordered_set<GE::EntityID>& selection)
{
    auto scene = source.snapshot();
    auto roots = selectedRoots(scene, selection);
    assert(!roots.empty());

    const auto first = roots.front();
    scene.setName(roots.size() == 1 && first.has<GE::NameComponent>() && !first.name().empty()
        ? first.name() : "New scene");

    std::unordered_set<GE::EntityID> keep;
    const auto keepSubtree = [&](this auto&& self, GE::Entity entity) -> void {
        keep.insert(entity.entityId);
        for (auto child = entity.firstChild(); child; child = child->nextChild())
            self(*child);
    };
    for (auto& root : roots) {
        if (root.hasParent())
            reparentKeepingWorldTransform(root, std::nullopt);
        keepSubtree(root);
    }

    if (auto camera = scene.activeCamera(); camera && !keep.contains(camera->entityId))
        scene.setActiveCamera(std::nullopt);

    // The retained subtrees are detached. Erasing a registry ID only invalidates its own iterator.
    auto& registry = scene.ecsRegistry();
    for (auto it = registry.begin(); it != registry.end();) {
        const auto id = *it++;
        if (!keep.contains(id))
            registry.deleteEntityID(id);
    }
    return scene;
}

void groupSelection(GE::Scene& scene, std::unordered_set<GE::EntityID>& selection)
{
    auto roots = selectedRoots(scene, selection);
    assert(!roots.empty());

    auto commonParent = roots.front().parent();
    if (!std::ranges::all_of(roots, [&](GE::Entity entity) { return entity.parent() == commonParent; }))
        commonParent.reset();

    auto group = scene.newEntity("Group");
    group.emplace<GE::TransformComponent>();
    if (commonParent)
        commonParent->addChild(group);
    group.updateTransformHierarchy();

    for (auto& entity : roots)
        reparentKeepingWorldTransform(entity, group);
    selectEntity(selection, group.entityId, false);
}

void deleteSelection(GE::Scene& scene, std::unordered_set<GE::EntityID>& selection)
{
    const auto camera = scene.activeCamera();
    std::unordered_set<GE::EntityID> deleted;
    deleted.reserve(selection.size());
    const auto deleteSubtree = [&](this auto&& self, GE::Entity entity) -> void {
        // A selected descendant may already have been deleted with its ancestor.
        if (!deleted.insert(entity.entityId).second)
            return;
        for (auto child : entity.children())
            self(child);
        if (camera == entity)
            scene.setActiveCamera(std::nullopt);
        entity.destroy();
    };
    for (auto id : selection) {
        if (!deleted.contains(id))
            deleteSubtree(GE::Entity{&scene.ecsRegistry(), id});
    }
    selection.clear();
}

enum class SelectionAction { none, group, erase, createScene };

bool sceneGrapRow(GE::Entity& entity, std::unordered_set<GE::EntityID>& selection, SceneGraphState& rename, SelectionAction& selectionAction)
{
    ZoneScoped;
    bool node_open = false;
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;

    const bool selected = selection.contains(entity.entityId);
    if (selected)
        flags |= ImGuiTreeNodeFlags_Selected;

    const bool editing = rename.entity == entity;
    if (editing) flags |= ImGuiTreeNodeFlags_AllowOverlap;
    if (entity.hasChild())
        node_open = ImGui::TreeNodeEx(uuids::to_string(entity.entityId).c_str(), flags, "%s", editing ? "" : entity.name().c_str());
    else {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        ImGui::TreeNodeEx(uuids::to_string(entity.entityId).c_str(), flags, "%s", editing ? "" : entity.name().c_str());
    }
    const auto rowMin = ImGui::GetItemRectMin();
    const auto rowMax = ImGui::GetItemRectMax();
    const bool clicked = ImGui::IsItemClicked();
    const bool doubleClickedName = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
        && ImGui::GetMousePos().x >= rowMin.x + ImGui::GetTreeNodeToLabelSpacing();
    const bool toggle = toggleSelectionModifier();
    if (!editing && !toggle && doubleClickedName) {
        rename.begin(entity);
        selectEntity(selection, entity.entityId, false);
    }
    else if (clicked && !editing)
        selectEntity(selection, entity.entityId, toggle);

    if (rename.entity != entity && ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload("dnd_entity", &entity, sizeof(GE::Entity));
        ImGui::TextUnformatted(entity.name().c_str());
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
        ImGui::EndDragDropTarget();
    }

    if (rename.entity != entity && ImGui::BeginPopupContextItem())
    {
        std::vector<MenuItem> items = {
            {"Rename", [&] { rename.begin(entity); selectEntity(selection, entity.entityId, false); }},
            {"Delete", [&] {
                if (!selected)
                    selectEntity(selection, entity.entityId, false);
                selectionAction = SelectionAction::erase;
            }},
        };
        if (selected && selection.size() > 1)
            items.emplace_back("Group", [&] { selectionAction = SelectionAction::group; });
        if (selected)
            items.emplace_back("Create scene from selection", [&] { selectionAction = SelectionAction::createScene; });

        menuFromPath(items);

        ImGui::EndPopup();
    }

    if (rename.entity == entity) renameField(entity, rename, rowMin, rowMax);

    if (node_open && entity.hasChild())
    {
        for (auto& child : entity.children()) {
            if (sceneGrapRow(child, selection, rename, selectionAction))
                ImGui::TreePop();
        }
    }

    return node_open;
}

} // namespace

std::optional<GE::Scene> renderSceneGraph(GE::Scene& editedScene, std::unordered_set<GE::EntityID>& selection,
    GE::AssetManager& assetManager, SceneGraphState& rename)
{
    ZoneScoped;
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, Theme::hierarchyIndentSpacing);
    if (rename.entity && (rename.entity->registry != &editedScene.ecsRegistry()
        || !editedScene.ecsRegistry().isValidEntityID(rename.entity->entityId)))
        rename.entity.reset();
    rename.rendered = false;
    auto selectionAction = SelectionAction::none;
    if (ImGui::BeginChild("scene_graph_child"))
    {
        TracyCZoneN(TracyCZoneN_a, "build_root_entities", true);
        std::vector<GE::Entity> rootEntities = editedScene.ecsRegistry()
            | GE::ECSView<GE::NameComponent, GE::ExcludeComponents<GE::ParentComponent>>()
            | GE::MakeEntity{}
            | std::ranges::to<std::vector>();
        TracyCZoneEnd(TracyCZoneN_a);

        TracyCZoneN(TracyCZoneN_b, "render_graph_rows", true);
        for (auto entity : rootEntities) {
            if (sceneGrapRow(entity, selection, rename, selectionAction))
                ImGui::TreePop();
        }
        TracyCZoneEnd(TracyCZoneN_b);
        if (rename.entity && !rename.rendered) rename.commit();

        if (ImGui::BeginPopupContextWindow("scene_graph_context", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            menuFromPath(std::to_array<MenuItem>({
                {"Add/Cube", [&] {
                    GE::Entity newEntity = editedScene.newEntity("cube");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::MeshComponent>(GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assetManager));
                    selectEntity(selection, newEntity.entityId, false);
                }},
                {"Add/Light", [&] {
                    GE::Entity newEntity = editedScene.newEntity("light");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::LightComponent>();
                    selectEntity(selection, newEntity.entityId, false);
                }},
                {"Add/Camera", [&] {
                    GE::Entity newEntity = editedScene.newEntity("camera");
                    newEntity.emplace<GE::TransformComponent>();
                    newEntity.emplace<GE::CameraComponent>();
                    selectEntity(selection, newEntity.entityId, false);
                }}
            }));
            if (selection.size() > 1 && ImGui::MenuItem("Group"))
                selectionAction = SelectionAction::group;
            if (!selection.empty() && ImGui::MenuItem("Delete"))
                selectionAction = SelectionAction::erase;
            if (!selection.empty() && ImGui::MenuItem("Create scene from selection"))
                selectionAction = SelectionAction::createScene;
            ImGui::EndPopup();
        }
        ImGui::EndChild();
    }
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("dnd_entity"); payload && payload->IsDelivery()) {
            assert(payload->DataSize == sizeof(GE::Entity));
            GE::Entity& droped = *reinterpret_cast<GE::Entity*>(payload->Data); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            if (droped.parent())
                reparentKeepingWorldTransform(droped, std::nullopt);
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::PopStyleVar();
    if (selectionAction == SelectionAction::group)
        groupSelection(editedScene, selection);
    else if (selectionAction == SelectionAction::erase)
        deleteSelection(editedScene, selection);
    else if (selectionAction == SelectionAction::createScene)
        return createSceneFromSelection(editedScene, selection);
    return std::nullopt;
}

}
