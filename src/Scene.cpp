#include "Game-Engine/Scene.hpp"
#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/Components.hpp"
#include "Game-Engine/ECSView.hpp"
#include "Game-Engine/ECSRegistry.hpp"
#include "Game-Engine/Entity.hpp"

#include <cassert>
#include <string>
#include <string_view>
#include <utility>

namespace GE
{

Scene::Scene(std::string name)
    : m_name(std::move(name))
{
}

const std::string& Scene::name() const
{
    return m_name;;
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
    Entity newEntity(&m_ecsRegistry, m_ecsRegistry.newEntityID());
    newEntity.emplace<NameComponent>(std::string(name));
    return newEntity;
}

Scene Scene::snapshot() const
{
    Scene result = *this;
    for (auto [mesh] : result.m_ecsRegistry | ECSView<MeshComponent>())
        mesh.mesh = AssetHandle<Mesh>(mesh.mesh.id());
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

std::vector<std::shared_future<void>> loadEntityAssets(ECSRegistry& registry, AssetManager& assets, std::optional<std::span<const EntityID>> ids)
{
    std::vector<std::shared_future<void>> completions;
    auto loadEntity = [&](EntityID id) {
        if (!registry.has<MeshComponent>(id))
            return;
        auto& handle = registry.get<MeshComponent>(id).mesh;
        if (!handle.isValid())
            handle = AssetHandle<Mesh>(handle.id(), assets);
        completions.push_back(handle.completion());
    };
    if (ids) {
        for (EntityID id : *ids)
            loadEntity(id);
    }
    else {
        for (EntityID id : registry)
            loadEntity(id);
    }
    return completions;
}

}
