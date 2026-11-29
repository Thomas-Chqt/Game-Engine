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
    : m_assetManager(desc.assetManager)
    , m_inputContext(desc.inputContext)
    , m_scriptLibrary(desc.scriptLibrary)
{
    assert(m_assetManager);
    for (const auto& scene : desc.scenes)
        m_scenes.push_back(scene.snapshot());
    std::ranges::sort(m_scenes, std::ranges::less{}, &Scene::name);

    m_rootScene = desc.rootScene.snapshot();
    for (auto& future : loadEntityAssets(m_rootScene.ecsRegistry(), *m_assetManager))
        future.get();
    if (m_scriptLibrary)
        setupSceneScripts(*this, m_rootScene, *m_scriptLibrary);
}

std::vector<std::shared_future<void>> Game::replaceRoot(std::string_view name)
{
    auto descriptorIt = std::ranges::lower_bound(m_scenes, name, std::ranges::less{}, &Scene::name);
    assert(descriptorIt != m_scenes.end());
    assert(descriptorIt->name() == name);
    m_rootScene = descriptorIt->snapshot();
    return loadEntityAssets(m_rootScene.ecsRegistry(), *m_assetManager);
}

void Game::setRootScene(std::string_view name)
{
    if (m_scriptLibrary)
        tearDownSceneScripts(*this, m_rootScene);
    m_inputContext.clearAllInputCallbacks();
    replaceRoot(name);
    if (m_scriptLibrary)
        setupSceneScripts(*this, m_rootScene, *m_scriptLibrary);
}

EntityIDMap Game::insertScene(std::string_view name, std::optional<EntityID> parent)
{
    auto source = std::ranges::lower_bound(m_scenes, name, std::ranges::less{}, &Scene::name);
    assert(source != m_scenes.end());
    assert(source->name() == name);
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

Game::~Game()
{
    if (m_scriptLibrary)
        tearDownSceneScripts(*this, m_rootScene);
    m_inputContext.clearAllInputCallbacks();
}

}
