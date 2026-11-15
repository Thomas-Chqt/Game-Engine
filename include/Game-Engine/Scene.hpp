#pragma once

#include "Game-Engine/ECSRegistry.hpp"
#include "Game-Engine/Entity.hpp"

#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace GE
{

class AssetManager;

class Scene
{
public:
    Scene() = default;
    explicit Scene(std::string name);

    const std::string& name() const;
    void setName(const std::string&);

    auto& ecsRegistry(this auto&& self) { return self.m_ecsRegistry; }
    auto activeCamera(this auto&& self);
    void setActiveCamera(std::optional<EntityID>);

    Entity newEntity(std::string_view name);
    Scene snapshot() const;
    EntityIDMap insert(const Scene&, std::optional<EntityID> parent = std::nullopt);
    void updateTransforms();

private:
    std::string m_name;
    ECSRegistry m_ecsRegistry;
    std::optional<EntityID> m_activeCameraId;
};

auto Scene::activeCamera(this auto&& self)
{
    return self.m_activeCameraId.transform([&](EntityID id) {
        return basic_entity{&self.m_ecsRegistry, id};
    });
}

std::vector<std::shared_future<void>> loadSceneAssets(Scene&, AssetManager&);
std::vector<std::shared_future<void>> loadSceneAssets(Scene&, AssetManager&, const EntityIDMap&);

}
