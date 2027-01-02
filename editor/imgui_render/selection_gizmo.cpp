#include "selection_gizmo.hpp"
#include "viewport_toolbar.hpp"

#include "ImGuizmo.h"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <array>
#include <cmath>
#include <optional>
#include <unordered_set>

namespace GE_Editor
{
namespace
{

constexpr std::array<ImGuizmo::OPERATION, 3> operations = {ImGuizmo::TRANSLATE, ImGuizmo::ROTATE, ImGuizmo::SCALE};

// A branch without a transform inherits its pose. Edit the first transforms below it.
void forEachTransformRoot(GE::Entity branch, const auto& fn)
{
    if (branch.has<GE::TransformComponent>()) {
        fn(branch);
        return;
    }
    for (auto child = branch.firstChild(); child; child = child->nextChild())
        forEachTransformRoot(*child, fn);
}

std::optional<glm::mat4> selectionPivot(GE::ECSRegistry& registry, const std::unordered_set<GE::EntityID>& selection)
{
    glm::vec3 center(0.0f);
    std::size_t count = 0;
    const auto add = [&](GE::Entity entity) {
        center += glm::vec3(entity.worldTransform()[3]);
        ++count;
    };
    for (auto id : selection) {
        GE::Entity entity{&registry, id};
        if (entity.has<GE::TransformComponent>())
            add(entity);
    }
    if (count == 0) {
        std::unordered_set<GE::EntityID> counted;
        for (auto id : selection) {
            forEachTransformRoot(GE::Entity{&registry, id}, [&](GE::Entity target) {
                if (counted.insert(target.entityId).second)
                    add(target);
            });
        }
    }
    if (count == 0)
        return std::nullopt;

    glm::mat4 pivot(1.0f);
    pivot[3] = glm::vec4(center / static_cast<float>(count), 1.0f);
    return pivot;
}

}

void SelectionGizmo::cancelIfSelectionChanged(const std::unordered_set<GE::EntityID>& selection)
{
    if ((m_singleDrag && (selection.size() != 1 || !selection.contains(m_singleDrag->entity.entityId)))
        || (!m_dragSelection.empty() && m_dragSelection != selection))
        cancel();
}

void SelectionGizmo::cancel()
{
    if (m_singleDrag || !m_dragSelection.empty())
        ImGuizmo::Enable(false);
    m_singleDrag.reset();
    m_dragSelection.clear();
    m_dragTransforms.clear();
}

bool SelectionGizmo::revertDrag()
{
    if (!m_singleDrag && m_dragSelection.empty())
        return false;

    const auto restore = [](GE::Entity entity, const GE::TransformComponent& original) {
        entity.get<GE::TransformComponent>() = original;
        entity.updateTransformHierarchy();
    };
    if (m_singleDrag)
        restore(m_singleDrag->entity, m_singleDrag->originalTransform);
    for (const auto& start : m_dragTransforms)
        restore(start.entity, start.originalTransform);

    cancel();
    return true;
}

bool SelectionGizmo::renderSingle(const glm::mat4& view, const glm::mat4& projection, GE::Entity entity, const GizmoSettings& settings)
{
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && revertDrag())
        return true;

    auto& transform = entity.get<GE::TransformComponent>();
    const auto beforeDrag = transform;
    const auto mode = settings.space == GizmoSpace::world ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    const bool changed = ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection),
        operations.at(static_cast<int>(settings.tool)), mode, glm::value_ptr(transform.worldTransform));
    const bool dragging = ImGuizmo::IsUsing();
    if (dragging && !m_singleDrag)
        m_singleDrag.emplace(entity, beforeDrag);

    if (changed) {
        glm::mat4 localTransform = transform.worldTransform;
        auto parent = entity.parent();
        if (parent && parent->has<GE::TransformComponent>())
            localTransform = glm::inverse(parent->worldTransform()) * transform.worldTransform;
        glm::vec3 skew;
        glm::vec4 perspective;
        glm::decompose(localTransform, transform.scale, transform.rotation, transform.position, skew, perspective);
        entity.updateTransformHierarchy();
    }
    if (!dragging)
        m_singleDrag.reset();
    return ImGuizmo::IsOver();
}

void SelectionGizmo::beginDrag(GE::ECSRegistry& registry, const std::unordered_set<GE::EntityID>& selection, const glm::mat4& startPivot)
{
    m_dragSelection = selection;
    m_startPivot = startPivot;

    for (auto id : selection) {
        GE::Entity entity{&registry, id};
        auto ancestor = entity.parent();
        while (ancestor && !selection.contains(ancestor->entityId))
            ancestor = ancestor->parent();
        if (ancestor)
            continue;

        forEachTransformRoot(entity, [&](GE::Entity target) {
            auto parent = target.parent();
            while (parent && !parent->has<GE::TransformComponent>())
                parent = parent->parent();
            const glm::mat4 parentWorld = parent ? parent->worldTransform() : glm::mat4(1.0f);
            const float determinant = glm::determinant(parentWorld);
            if (determinant == 0.0f || !std::isfinite(determinant))
                return;

            const auto& transform = target.get<GE::TransformComponent>();
            const auto unscaledLocal = glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4_cast(transform.rotation);
            m_dragTransforms.push_back({target, glm::inverse(parentWorld), parentWorld * unscaledLocal, transform});
        });
    }
}

bool SelectionGizmo::render(const glm::mat4& view, const glm::mat4& projection, GE::ECSRegistry& registry,
    const std::unordered_set<GE::EntityID>& selection, GizmoTool tool)
{
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && revertDrag())
        return true;

    const bool uniformScale = tool == GizmoTool::scale;
    if (m_dragSelection.empty()) {
        const auto pivot = selectionPivot(registry, selection);
        if (!pivot)
            return false;
        if ((projection * view * (*pivot)[3]).z < 0.001f)
            return false;
        m_pivot = *pivot;
    }

    const auto pivotBeforeDrag = m_pivot;
    if (uniformScale)
        ImGuizmo::SetAxisMask(true, true, true);
    const bool changed = ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection),
        operations.at(static_cast<int>(tool)), ImGuizmo::WORLD, glm::value_ptr(m_pivot));
    const bool hovered = ImGuizmo::IsOver();
    if (uniformScale)
        ImGuizmo::SetAxisMask(false, false, false);

    const bool dragging = ImGuizmo::IsUsing();
    if (m_dragSelection.empty() && (dragging || changed))
        beginDrag(registry, selection, pivotBeforeDrag);

    if (changed) {
        const auto delta = m_pivot * glm::inverse(m_startPivot);
        for (auto& start : m_dragTransforms) {
            const auto localTransform = start.inverseParent * delta * start.unscaledWorld;
            auto& transform = start.entity.get<GE::TransformComponent>();
            transform.position = glm::vec3(localTransform[3]);
            if (uniformScale)
                transform.scale = start.originalTransform.scale * glm::length(glm::vec3(m_pivot[0]));
            else if (tool == GizmoTool::rotate) {
                glm::vec3 scale, position, skew;
                glm::vec4 perspective;
                glm::quat rotation;
                if (glm::decompose(localTransform, scale, rotation, position, skew, perspective))
                    transform.rotation = rotation;
            }
            start.entity.updateTransformHierarchy();
        }
    }
    if (!dragging) {
        m_dragSelection.clear();
        m_dragTransforms.clear();
    }
    return hovered;
}

}
