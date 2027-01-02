#pragma once

#include <Game-Engine/Entity.hpp>

#include <imgui.h>

#include <optional>
#include <vector>

namespace GE_Editor
{
struct SceneGraphState
{
    std::optional<GE::Entity> entity;
    std::vector<char> buffer;
    bool focus = false;
    bool rendered = false;

    void commit();
    void begin(GE::Entity target);
};
} // namespace GE_Editor
