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

namespace GE
{

class GE_API Game
{
public:
    struct Descriptor
    {
        AssetManager* assetManager;
        InputContext inputContext;
        Scene rootScene;
        const ScriptLibrary* scriptLibrary;
    };

public:
    Game() = delete;
    Game(const Game&) = delete;
    Game(Game&&) = delete;

    Game(const Descriptor&);

    void update(float deltaTime);

    auto& inputContext(this auto&& self) { return self.m_inputContext; }

    auto& rootScene(this auto&& self) { return self.m_rootScene; }

    ~Game();

private:
    InputContext m_inputContext;
    Scene m_rootScene;
    const ScriptLibrary* m_scriptLibrary = nullptr;

public:
    Game& operator = (const Game&) = delete;
    Game& operator = (Game&&) = delete;
};

}

#endif
