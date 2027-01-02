/*
 * ---------------------------------------------------
 * Game.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "Game-Engine/Game.hpp"
#include "Game-Engine/ScriptLibrary.hpp"
#include "Game-Engine/ECSView.hpp"
#include "Game-Engine/Scene.hpp"

#include <algorithm>
#include <cassert>
#include <future>
#include <memory>
#include <utility>

namespace GE
{

namespace
{

void setupScript(Game& game, Entity entity, const ScriptLibrary& scriptLibrary)
{
    ScriptComponent& scriptComponent = entity.get<ScriptComponent>();
    scriptComponent.instance = scriptLibrary.makeScriptInstance(scriptComponent.name);
    assert(scriptComponent.instance);
    for (const std::string& parameterName : scriptLibrary.listScriptParameterNames(scriptComponent.name))
    {
        auto it = std::ranges::find_if(scriptComponent.parameters, [&](const auto& parameter) {
            return parameter.first == parameterName;
        });
        scriptLibrary.setScriptParameter(
            scriptComponent.name,
            parameterName,
            *scriptComponent.instance,
            it == scriptComponent.parameters.end() ? scriptLibrary.getScriptDefaultParameterValue(scriptComponent.name, parameterName) : it->second
        );
    }
    scriptComponent.instance->setup(entity, game);
}

void setupSceneScripts(Game& game, Scene& scene, const ScriptLibrary& scriptLibrary)
{
    for (Entity entity : scene.ecsRegistry() | ECSView<ScriptComponent>() | std::views::transform([&](auto id) { return Entity{ &scene.ecsRegistry(), id }; }))
        setupScript(game, entity, scriptLibrary);
}

void tearDownSceneScripts(Game& game, Scene& scene)
{
    for (Entity entity : scene.ecsRegistry() | ECSView<ScriptComponent>() | std::views::transform([&](auto id) { return Entity{ &scene.ecsRegistry(), id }; }))
    {
        ScriptComponent& scriptComponent = entity.get<ScriptComponent>();
        assert(scriptComponent.instance);
        scriptComponent.instance->teardown(entity, game);
        scriptComponent.instance.reset();
    }
}

}

Game::Game(const Descriptor& desc)
    : m_inputContext(desc.inputContext)
    , m_rootScene(desc.rootScene)
    , m_scriptLibrary(desc.scriptLibrary)
{
    assert(desc.assetManager);

    for (auto& future : loadEntityAssets(m_rootScene.ecsRegistry(), *desc.assetManager))
        future.get();
    if (m_scriptLibrary)
        setupSceneScripts(*this, m_rootScene, *m_scriptLibrary);
}

void Game::update(float deltaTime)
{
    for (auto [scriptComponent] : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>())
    {
        if (scriptComponent.instance)
            scriptComponent.instance->onUpdate(deltaTime);
    }
}

Game::~Game()
{
    if (m_scriptLibrary)
        tearDownSceneScripts(*this, m_rootScene);
    m_inputContext.clearAllInputCallbacks();
}

}
