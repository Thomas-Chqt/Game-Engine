#include "Game-Engine/Scene.hpp"
#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/Components.hpp"
#include "Game-Engine/ECSView.hpp"

#include <cassert>
#include <utility>

namespace GE
{

Scene::Scene(std::string name) : m_name(std::move(name))
{
}

const std::string& Scene::name() const
{
    return m_name;
}

void Scene::setName(const std::string& name)
{
    m_name = name;
}

void Scene::setActiveCamera(std::optional<EntityID> id)
{
    assert(!id || m_ecsRegistry.isValidEntityID(*id));
    m_activeCameraId = id;
}

Entity Scene::newEntity(std::string_view name)
{
    Entity entity{&m_ecsRegistry, m_ecsRegistry.newEntityID()};
    entity.emplace<NameComponent>(std::string(name));
    return entity;
}

Scene Scene::snapshot() const
{
    Scene result = *this;
    for (auto [mesh] : result.m_ecsRegistry | ECSView<MeshComponent>())
        mesh.mesh.lease = {};
    for (auto [script] : result.m_ecsRegistry | ECSView<ScriptComponent>())
        script.instance.reset();
    return result;
}

EntityIDMap Scene::insert(const Scene& source, std::optional<EntityID> parent)
{
    assert(this != &source);
    assert(!parent || m_ecsRegistry.isValidEntityID(*parent));
    std::vector<EntityID> roots;
    for (EntityID id : source.m_ecsRegistry) {
        if (!const_Entity{&source.m_ecsRegistry, id}.parent())
            roots.push_back(id);
    }
    auto ids = m_ecsRegistry.insert(source.m_ecsRegistry);
    for (EntityID id : roots) {
        Entity copy{&m_ecsRegistry, ids.at(id)};
        if (parent) {
            Entity destinationParent{&m_ecsRegistry, *parent};
            destinationParent.addChild(copy);
        }
        copy.updateTransformHierarchy();
    }
    return ids;
}

void Scene::updateTransforms()
{
    for (EntityID id : m_ecsRegistry) {
        Entity entity{&m_ecsRegistry, id};
        if (!entity.parent())
            entity.updateTransformHierarchy();
    }
}

namespace
{

template<typename IDs>
std::vector<std::shared_future<void>> loadEntityAssets(Scene& scene, AssetManager& assets, const IDs& ids)
{
    std::vector<std::shared_future<void>> completions;
    for (EntityID id : ids) {
        if (!scene.ecsRegistry().has<MeshComponent>(id))
            continue;
        auto& handle = scene.ecsRegistry().get<MeshComponent>(id).mesh;
        if (!handle.lease)
            handle.lease = assets.load(handle.id);
        completions.push_back(handle.lease.completion());
    }
    return completions;
}

}

std::vector<std::shared_future<void>> loadSceneAssets(Scene& scene, AssetManager& assets)
{
    return loadEntityAssets(scene, assets, scene.ecsRegistry());
}

std::vector<std::shared_future<void>> loadSceneAssets(Scene& scene, AssetManager& assets, const EntityIDMap& ids)
{
    return loadEntityAssets(scene, assets, ids | std::views::values);
}

}
