#include "convert_project.hpp"
#include "convert_components.hpp" // IWYU pragma: keep
#include "convert_input.hpp"      // IWYU pragma: keep
#include "convert_asset.hpp"      // IWYU pragma: keep
#include "convert_vector.hpp"     // IWYU pragma: keep

#include "Project.hpp"
#include "EditorCamera.hpp"

#include <Game-Engine/Scene.hpp>
#include <Game-Engine/Entity.hpp>

#include <cassert>
#include <utility>

namespace YAML
{

template<>
struct convert<GE::Scene>
{
    static Node encode(const GE::Scene& rhs, const GE_Editor::AssetSaveIndices& indices)
    {
        Node node;
        node["name"] = rhs.name();
        node["activeCamera"] = rhs.activeCamera().transform([](const auto& camera) { return camera.entityId; });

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
                    {id, std::move(components)}, indices));
            }
            node["entities"] = entities;
        }

        return node;
    }

    static bool decode(const Node& node, GE::Scene& rhs, const GE_Editor::AssetLoadIDs& ids)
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
            if (!convert<decltype(decoded)>::decode(entityNode, decoded, ids))
                return false;
            auto& [entityId, components] = decoded;
            rhs.ecsRegistry().registerEntityID(entityId);
            GE::Entity entity{&rhs.ecsRegistry(), entityId};
            for (const GE::ComponentVariant& component : components)
                std::visit([&]<typename ComponentT>(const ComponentT& value) { entity.emplace<ComponentT>(value); }, component);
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

    if (rhs.resourceDir.has_value())
        node["resourceDir"] = rhs.resourceDir->string();

    if (rhs.scriptLibPath.has_value())
        node["scriptLib"] = std::filesystem::path(*rhs.scriptLibPath).replace_extension().string();

    GE_Editor::AssetSaveIndices indices;
    node["assets"] = GE_Editor::encodeAssetRecords(registry, indices);

    if (rhs.inputs.empty() == false)
        node["inputs"] = rhs.inputs;

    Node scenes(NodeType::Sequence);
    for (const auto& scene : rhs.scenes)
        scenes.push_back(convert<GE::Scene>::encode(scene, indices));
    node["scenes"] = scenes;
    node["rootScene"] = convert<GE::Scene>::encode(rhs.rootScene, indices);

    node["editorCamera"] = rhs.editorCamera;

    if (rhs.selectedEntityId.has_value())
        node["selectedEntity"] = *rhs.selectedEntityId;

    node["imguiSettings"] = rhs.imguiSettings;
    return node;
}

bool convert<GE_Editor::Project>::decode(const Node& node, GE_Editor::Project& rhs)
{
    if (!node.IsMap())
        return false;
    if (!node["name"] || !node["assets"] || !node["scenes"] || !node["rootScene"] || !node["editorCamera"] || !node["imguiSettings"])
        return false;
    if (!node["scenes"] || !node["scenes"].IsSequence())
        return false;

    rhs.name = node["name"].as<std::string>();

    rhs.resourceDir = node["resourceDir"] ? std::make_optional(std::filesystem::path(node["resourceDir"].as<std::string>())) : std::nullopt;

    if (node["scriptLib"]) {
        rhs.scriptLibPath = std::filesystem::path(node["scriptLib"].as<std::string>());
        rhs.scriptLibPath->replace_extension(GE_SHARED_LIBRARY_EXTENSION);
    }
    else {
        rhs.scriptLibPath = std::nullopt;
    }

    GE_Editor::AssetLoadIDs ids;
    if (!GE_Editor::decodeAssetRecords(node["assets"], rhs.assets, ids))
        return false;

    rhs.inputs = node["inputs"]
        ? node["inputs"].as<std::vector<std::pair<std::string, GE::VInput>>>()
        : std::vector<std::pair<std::string, GE::VInput>>{};

    rhs.scenes.clear();
    for (const Node& sceneNode : node["scenes"]) {
        GE::Scene scene;
        if (!convert<GE::Scene>::decode(sceneNode, scene, ids))
            return false;
        rhs.scenes.push_back(std::move(scene));
    }

    if (!convert<GE::Scene>::decode(node["rootScene"], rhs.rootScene, ids))
        return false;

    rhs.editorCamera = node["editorCamera"].as<GE_Editor::EditorCamera>();

    rhs.selectedEntityId = node["selectedEntity"]
        ? node["selectedEntity"].as<std::optional<GE::EntityID>>()
        : std::nullopt;

    rhs.imguiSettings = node["imguiSettings"].as<std::string>();

    return true;
}

}
