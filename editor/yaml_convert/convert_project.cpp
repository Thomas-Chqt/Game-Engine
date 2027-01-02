#include "convert_project.hpp"
#include "convert_components.hpp" // IWYU pragma: keep
#include "convert_input.hpp"      // IWYU pragma: keep
#include "convert_asset.hpp"      // IWYU pragma: keep
#include "convert_vector.hpp"     // IWYU pragma: keep

#include "Project.hpp"
#include "EditorCamera.hpp"

#include <Game-Engine/AssetID.hpp>
#include <Game-Engine/AssetTypes.hpp>
#include <Game-Engine/Components.hpp>
#include <Game-Engine/Scene.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/ECSView.hpp>

#include <uuid.h>
#include <yaml-cpp/node/node.h>

#include <algorithm>
#include <format>
#include <utility>
#include <variant>

namespace YAML
{

template<>
struct convert<GE::Scene>
{
    static Node encode(const GE::Scene& rhs)
    {
        Node node;
        node["name"] = rhs.name();
        if (const auto camera = rhs.activeCamera())
            node["activeCamera"] = camera->entityId;

        if (rhs.ecsRegistry().entityCount() > 0)
        {
            Node entities(NodeType::Sequence);
            for (GE::EntityID id : rhs.ecsRegistry()) {
                std::vector<GE::ComponentVariant> components;
                GE::forEachType<GE::ECSComponentTypes>([&]<typename ComponentT>() {
                    if (rhs.ecsRegistry().template has<ComponentT>(id))
                        components.emplace_back(rhs.ecsRegistry().template get<ComponentT>(id));
                });
                entities.push_back(convert<std::pair<GE::EntityID, std::vector<GE::ComponentVariant>>>::encode(
                    {id, std::move(components)}));
            }
            node["entities"] = entities;
        }

        return node;
    }

    static bool decode(const Node& node, GE::Scene& rhs)
    {
        if (!node.IsMap() || !node["name"])
            return false;

        rhs = GE::Scene{};
        rhs.setName(node["name"].as<std::string>());
        const auto camera = node["activeCamera"] ? node["activeCamera"].as<std::optional<GE::EntityID>>() : std::nullopt;

        if (!node["entities"])
            return !camera;
        if (!node["entities"].IsSequence())
            return false;

        for (const Node& entityNode : node["entities"])
        {
            std::pair<GE::EntityID, std::vector<GE::ComponentVariant>> decoded;
            if (!convert<decltype(decoded)>::decode(entityNode, decoded))
                return false;
            auto& [entityId, components] = decoded;
            if (rhs.ecsRegistry().isValidEntityID(entityId))
                return false;
            rhs.ecsRegistry().registerEntityID(entityId);
            GE::Entity entity{&rhs.ecsRegistry(), entityId};
            for (const GE::ComponentVariant& component : components) {
                if (!std::visit([&]<typename ComponentT>(const ComponentT& value) {
                    if (entity.has<ComponentT>())
                        return false;
                    entity.emplace<ComponentT>(value);
                    return true;
                }, component))
                    return false;
            }
        }

        if (camera && !rhs.ecsRegistry().isValidEntityID(*camera))
            return false;
        rhs.setActiveCamera(camera);
        return true;
    }
};

template<>
struct convert<GE_Editor::EditorCamera>
{
    static Node encode(const GE_Editor::EditorCamera& rhs)
    {
        Node node;
        node["position"] = rhs.m_position;
        node["rotation"] = rhs.m_rotation;
        node["fov"] = rhs.m_fov;
        node["zFar"] = rhs.m_zFar;
        node["zNear"] = rhs.m_zNear;
        return node;
    }

    static bool decode(const Node& node, GE_Editor::EditorCamera& rhs)
    {
        if (!node.IsMap())
            return false;
        rhs.m_position = node["position"] ? node["position"].as<glm::vec3>() : glm::vec3{ 0.0f, 0.0f, 0.0f };
        if (const Node rotationNode = node["rotation"])
        {
            rhs.m_rotation = rotationNode["w"]
                ? rotationNode.as<glm::quat>()
                : glm::normalize(glm::quat(rotationNode.as<glm::vec3>()));
        }
        else
        {
            rhs.m_rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        }
        rhs.m_fov = node["fov"] ? node["fov"].as<float>() : glm::radians(60.0f);
        rhs.m_zFar = node["zFar"] ? node["zFar"].as<float>() : 1000.0f;
        rhs.m_zNear = node["zNear"] ? node["zNear"].as<float>() : 0.1f;
        return true;
    }
};

Node convert<GE_Editor::Project>::encode(const GE_Editor::Project& rhs, const GE::AssetRegistry& registry)
{
    Node node;

    node["name"] = rhs.name;

    if (rhs.scriptLibPath.has_value())
        node["scriptLib"] = std::filesystem::path(*rhs.scriptLibPath).replace_extension().string();

    std::vector<GE::AssetID> pending;
    const auto collectMeshIDs = [&](const GE::Scene& scene) {
        for (auto [mesh] : scene.ecsRegistry() | GE::const_ECSView<GE::MeshComponent>())
            pending.push_back(mesh.mesh.id());
    };
    collectMeshIDs(rhs.rootScene);
    for (const auto& scene : rhs.scenes)
        collectMeshIDs(scene);

    node["assets"] = GE_Editor::encodeAssetRecords(registry, std::move(pending));
    node["root_scene"] = convert<GE::Scene>::encode(rhs.rootScene);

    if (rhs.inputs.empty() == false)
        node["inputs"] = rhs.inputs;

    Node scenes(NodeType::Sequence);
    for (const auto& scene : rhs.scenes)
        scenes.push_back(convert<GE::Scene>::encode(scene));
    node["scenes"] = scenes;

    node["editorCamera"] = rhs.editorCamera;

    std::vector<GE::EntityID> selectedEntities(rhs.selectedEntityIds.begin(), rhs.selectedEntityIds.end());
    std::sort(selectedEntities.begin(), selectedEntities.end());
    node["selectedEntities"] = selectedEntities;

    node["imguiSettings"] = rhs.imguiSettings;
    return node;
}

bool convert<GE_Editor::Project>::decode(const Node& node, GE_Editor::Project& rhs)
{
    if (!node.IsMap())
        return false;
    if (!node["name"] || !node["assets"] || !node["scenes"] || !node["root_scene"] || !node["editorCamera"] || !node["imguiSettings"])
        return false;
    if (!node["scenes"].IsSequence())
        return false;

    rhs.name = node["name"].as<std::string>();

    if (node["scriptLib"]) {
        rhs.scriptLibPath = std::filesystem::path(node["scriptLib"].as<std::string>());
        rhs.scriptLibPath->replace_extension(GE_SHARED_LIBRARY_EXTENSION);
    }
    else {
        rhs.scriptLibPath = std::nullopt;
    }

    if (!GE_Editor::decodeAssetRecords(node["assets"], rhs.assets))
        return false;

    rhs.inputs = node["inputs"]
        ? node["inputs"].as<std::vector<std::pair<std::string, GE::VInput>>>()
        : std::vector<std::pair<std::string, GE::VInput>>{};

    const auto decodeScene = [&](const Node& sceneNode, GE::Scene& scene) {
        if (!convert<GE::Scene>::decode(sceneNode, scene))
            return false;
        for (auto [mesh] : std::as_const(scene).ecsRegistry() | GE::const_ECSView<GE::MeshComponent>()) {
            const auto id = mesh.mesh.id();
            const auto it = rhs.assets.records().find(id);
            if (it == rhs.assets.records().end() || it->second->type() != GE::AssetType::mesh)
                throw RepresentationException(sceneNode.Mark(), std::format(
                    "scene {} references a missing or wrong-type mesh {}", scene.name(), uuids::to_string(id)));
        }
        return true;
    };

    if (!decodeScene(node["root_scene"], rhs.rootScene))
        return false;

    rhs.scenes.clear();
    for (const Node& sceneNode : node["scenes"]) {
        GE::Scene scene;
        if (!decodeScene(sceneNode, scene))
            return false;
        rhs.scenes.push_back(std::move(scene));
    }

    rhs.editorCamera = node["editorCamera"].as<GE_Editor::EditorCamera>();

    rhs.selectedEntityIds.clear();
    if (const auto selectedEntities = node["selectedEntities"]) {
        if (!selectedEntities.IsSequence())
            return false;
        for (const auto& entity : selectedEntities)
            rhs.selectedEntityIds.insert(entity.as<GE::EntityID>());
    }
    else if (const auto selectedEntity = node["selectedEntity"]) {
        if (const auto id = selectedEntity.as<std::optional<GE::EntityID>>())
            rhs.selectedEntityIds.insert(*id);
    }

    rhs.imguiSettings = node["imguiSettings"].as<std::string>();

    return true;
}

}
