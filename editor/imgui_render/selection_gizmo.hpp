#pragma once

#include <Game-Engine/Entity.hpp>

#include <cstdint>
#include <optional>
#include <unordered_set>
#include <vector>

namespace GE_Editor
{

enum class GizmoTool : uint8_t;
struct GizmoSettings;

class SelectionGizmo
{
public:
    void cancelIfSelectionChanged(const std::unordered_set<GE::EntityID>& selection);
    void cancel();
    bool renderSingle(const glm::mat4& view, const glm::mat4& projection, GE::Entity, const GizmoSettings&);
    bool render(const glm::mat4& view, const glm::mat4& projection, GE::ECSRegistry&, const std::unordered_set<GE::EntityID>& selection, GizmoTool);

private:
    struct SingleDrag
    {
        GE::Entity entity;
        GE::TransformComponent originalTransform;
    };

    struct TransformAtDragStart
    {
        GE::Entity entity;
        glm::mat4 inverseParent;
        glm::mat4 unscaledWorld;
        GE::TransformComponent originalTransform;
    };

    bool revertDrag();
    void beginDrag(GE::ECSRegistry&, const std::unordered_set<GE::EntityID>& selection, const glm::mat4& startPivot);

    std::optional<SingleDrag> m_singleDrag;
    std::unordered_set<GE::EntityID> m_dragSelection;
    std::vector<TransformAtDragStart> m_dragTransforms;
    glm::mat4 m_startPivot{1.0f};
    glm::mat4 m_pivot{1.0f};
};

}
