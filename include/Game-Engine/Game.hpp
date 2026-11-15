/*
 * ---------------------------------------------------
 * Game.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#ifndef GAME_HPP
#define GAME_HPP

#include "Game-Engine/Export.hpp"
#include "Game-Engine/InputContext.hpp"
#include "Game-Engine/Scene.hpp"
#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/ScriptLibrary.hpp"

#include <future>
#include <string>
#include <vector>

namespace GE
{

class GE_API Game
{
public:
    struct Descriptor
    {
        AssetManager* assetManager;
        InputContext inputContext;
        std::vector<Scene> scenes;
        std::string startSceneName;
        const ScriptLibrary* scriptLibrary;
    };

public:
    Game() = delete;
    Game(const Game&) = delete;
    Game(Game&&) = delete;

    Game(const Descriptor&);

    auto& inputContext(this auto&& self) { return self.m_inputContext; }

    auto& rootScene(this auto&& self) { return self.m_rootScene; }
    // Structural scene changes from script callbacks are currently unsupported (UB).
    void setRootScene(std::string_view name);
    EntityIDMap insertScene(std::string_view name, std::optional<EntityID> parent = std::nullopt);
    void update();

    ~Game();

private:
    AssetManager* m_assetManager = nullptr;
    InputContext m_inputContext;
    std::vector<Scene> m_scenes;
    Scene m_rootScene;
    const ScriptLibrary* m_scriptLibrary = nullptr;
    std::vector<std::shared_future<void>> m_pendingLoads;
#ifndef NDEBUG
    bool m_inScriptCallback = false;
#endif

    void replaceRoot(std::string_view);
    void setupScripts();
    void tearDownScripts();

public:
    Game& operator = (const Game&) = delete;
    Game& operator = (Game&&) = delete;
};

}

#endif
