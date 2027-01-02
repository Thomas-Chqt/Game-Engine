/*
 * ---------------------------------------------------
 * Project.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#ifndef PROJECT_HPP
#define PROJECT_HPP

#include "EditorCamera.hpp"
#include "Game-Engine/Input.hpp"

#include <Game-Engine/AssetRegistry.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/Game.hpp>
#include <Game-Engine/InputContext.hpp>
#include <Game-Engine/Scene.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace GE_Editor
{

struct Project
{
    std::string name;

    std::optional<std::filesystem::path> scriptLibPath;

    GE::AssetRegistry assets;

    std::vector<std::pair<std::string, GE::VInput>> inputs;

    std::vector<GE::Scene> scenes;
    GE::Scene rootScene;

    EditorCamera editorCamera;
    std::unordered_set<GE::EntityID> selectedEntityIds;

    std::string imguiSettings;
};

Project makeDefaultProject();

}

#endif // PROJECT_HPP
