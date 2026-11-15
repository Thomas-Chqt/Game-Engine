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

#ifndef NDEBUG
struct ScriptCallbackScope
{
    bool& active;
    explicit ScriptCallbackScope(bool& active) : active(active) { assert(!active); active = true; }
    ~ScriptCallbackScope() { active = false; }
};
#endif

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
    replaceRoot(desc.startSceneName);
    for (auto& future : m_pendingLoads)
        future.get();
    m_pendingLoads.clear();
    setupScripts();
}

void Game::replaceRoot(std::string_view name)
{
    auto it = std::ranges::find_if(m_scenes, [&](const Scene& scene) { return scene.name() == name; });
    assert(it != m_scenes.end());
    m_rootScene = it->snapshot();
    m_rootScene.updateTransforms();
    m_pendingLoads = loadSceneAssets(m_rootScene, *m_assetManager);
}

void Game::setupScripts()
{
    if (!m_scriptLibrary)
        return;
#ifndef NDEBUG
    ScriptCallbackScope scope(m_inScriptCallback);
#endif
    for (Entity entity : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>() | MakeEntity{})
        setupScript(*this, entity, *m_scriptLibrary);
}

void Game::tearDownScripts()
{
    if (!m_scriptLibrary)
        return;
#ifndef NDEBUG
    ScriptCallbackScope scope(m_inScriptCallback);
#endif
    for (Entity entity : m_rootScene.ecsRegistry() | ECSView<ScriptComponent>() | MakeEntity{}) {
        auto& script = entity.get<ScriptComponent>();
        assert(script.instance);
        script.instance->teardown(entity, *this);
        script.instance.reset();
    }
}

void Game::setRootScene(std::string_view name)
{
#ifndef NDEBUG
    assert(!m_inScriptCallback);
#endif
    tearDownScripts();
    m_inputContext.clearAllInputCallbacks();
    replaceRoot(name);
    setupScripts();
}

EntityIDMap Game::insertScene(std::string_view name, std::optional<EntityID> parent)
{
#ifndef NDEBUG
    assert(!m_inScriptCallback);
#endif
    auto source = std::ranges::find_if(m_scenes, [&](const Scene& scene) { return scene.name() == name; });
    assert(source != m_scenes.end());
    auto ids = m_rootScene.insert(*source, parent);
    auto completions = loadSceneAssets(m_rootScene, *m_assetManager, ids);
    m_pendingLoads.insert(m_pendingLoads.end(), completions.begin(), completions.end());
    if (m_scriptLibrary) {
#ifndef NDEBUG
        ScriptCallbackScope scope(m_inScriptCallback);
#endif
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
#ifndef NDEBUG
    assert(!m_inScriptCallback);
#endif
    std::erase_if(m_pendingLoads, [](auto& future) {
        if (future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        future.get();
        return true;
    });
#ifndef NDEBUG
    ScriptCallbackScope scope(m_inScriptCallback);
#endif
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
