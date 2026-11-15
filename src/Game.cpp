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

}

Game::Game(const Descriptor& desc)
    : m_assetManager(desc.assetManager)
    , m_inputContext(desc.inputContext)
    , m_scriptLibrary(desc.scriptLibrary)
{
    assert(m_assetManager);
    for (const auto& scene : desc.scenes)
        m_scenes.push_back(scene.snapshot());
    for (auto& future : replaceRoot(desc.startSceneName))
        future.get();
    setupScripts();
}

std::vector<std::shared_future<void>> Game::replaceRoot(std::string_view name)
{
    auto it = std::ranges::find_if(m_scenes, [&](const Scene& scene) { return scene.name() == name; });
    assert(it != m_scenes.end());
    m_rootScene = it->snapshot();
    m_rootScene.updateTransforms();
    return loadEntityAssets(m_rootScene.ecsRegistry(), *m_assetManager);
}

void Game::setupScripts()
{
    if (!m_scriptLibrary)
        return;
    for (Entity entity : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>() | MakeEntity{})
        setupScript(*this, entity, *m_scriptLibrary);
}

void Game::tearDownScripts()
{
    if (!m_scriptLibrary)
        return;
    for (Entity entity : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>() | MakeEntity{}) {
        auto& script = entity.get<ScriptComponent>();
        assert(script.instance);
        script.instance->teardown(entity, *this);
        script.instance.reset();
    }
}

void Game::setRootScene(std::string_view name)
{
    tearDownScripts();
    m_inputContext.clearAllInputCallbacks();
    replaceRoot(name);
    setupScripts();
}

EntityIDMap Game::insertScene(std::string_view name, std::optional<EntityID> parent)
{
    auto source = std::ranges::find_if(m_scenes, [&](const Scene& scene) { return scene.name() == name; });
    assert(source != m_scenes.end());
    auto ids = m_rootScene.insert(*source, parent);
    const auto insertedIds = ids | std::views::values | std::ranges::to<std::vector>();
    loadEntityAssets(m_rootScene.ecsRegistry(), *m_assetManager, std::span<const EntityID>(insertedIds));
    if (m_scriptLibrary) {
        for (const auto& [original, id] : ids) {
            (void)original;
            Entity entity{&m_rootScene.ecsRegistry(), id};
            if (entity.has<ScriptComponent>())
                setupScript(*this, entity, *m_scriptLibrary);
        }
    }
    return ids;
}

void Game::update()
{
    for (auto [script] : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>()) {
        if (script.instance)
            script.instance->onUpdate();
    }
}

Game::~Game()
{
    tearDownScripts();
    m_inputContext.clearAllInputCallbacks();
}

}
