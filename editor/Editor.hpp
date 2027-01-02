/*
 * ---------------------------------------------------
 * Editor.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/09/02 16:04:23
 * ---------------------------------------------------
 */

#ifndef EDITOR_HPP
#define EDITOR_HPP

#include "ImGuiInputContext.hpp"
#include "Project.hpp"

#include <Game-Engine/Application.hpp>
#include <Game-Engine/FrameGraph.hpp>
#include <Game-Engine/InputContext.hpp>
#include <Game-Engine/Input.hpp>
#include <Game-Engine/ScriptLibrary.hpp>
#include <Game-Engine/Scene.hpp>
#include <Game-Engine/Entity.hpp>

#include <future>
#include <functional>
#include <memory>

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace GE_Editor
{

struct EditorUiState;

class Editor : public GE::Application
{
public:
    Editor() = delete;
    Editor(const Editor&) = delete;
    Editor(Editor&&) = delete;

    Editor(std::span<const char*> args);

    void onUpdate(float deltaTime) override;
    void onEvent(GE::Event& event) override;

    void recordFrameGraph(GE::FrameGraphBuilder&) override;

    void loadProject(Project&&);
    void saveProject();

    void setRootScene(GE::Scene);
    void reloadScriptLib();

    void startGame();
    void stopGame();

    ~Editor() override;

private:
    void setPrimaryInputContext(GE::InputContext&);
    void processDropedFiles();
    void renderImgui(float deltaTime);
    void insertScene(const GE::Scene&);
    void selectAllEntities();

    std::unique_ptr<EditorUiState> m_uiState;

    std::unique_ptr<void, std::function<void(void*)>> m_imguiGuard;

    GE::InputContext m_editorInputContext;
    ImGuiInputContext m_imguiInputContext;

    std::optional<std::filesystem::path> m_projectFilePath;

    std::string m_projectName;

    std::optional<std::filesystem::path> m_scriptLibPath;

    std::vector<std::pair<std::string, GE::VInput>> m_gameInputs;

    std::vector<GE::Scene> m_scenes;

    EditorCamera m_editorCamera;
    GE::Scene m_editorRootScene;
    std::unordered_set<GE::EntityID> m_selectedEntities;

    std::optional<GE::Game> m_game;

    std::pair<uint32_t, uint32_t> m_viewportSize = {0, 0};
    struct ViewportReadbackRequest
    {
        std::pair<uint32_t, uint32_t> mousePosition;
        bool toggleSelection;
    };
    std::optional<ViewportReadbackRequest> m_viewportReadbackRequest;
    std::future<std::optional<GE::EntityID>> m_viewportReadbackFuture;
    bool m_viewportReadbackToggleSelection = false;

    std::optional<GE::ScriptLibrary> m_scriptLibrary;

public:
    Editor& operator=(const Editor&) = delete;
    Editor& operator=(Editor&&) = delete;
};

} // namespace GE

#endif // EDITOR_HPP
