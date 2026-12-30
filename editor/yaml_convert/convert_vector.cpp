#include "convert_vector.hpp"

#include <yaml-cpp/yaml.h>
#include <glm/ext/vector_float4.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace YAML
{

Node convert<glm::vec2>::encode(const glm::vec2& rhs)
{
    Node node;
    node["x"] = rhs.x;
    node["y"] = rhs.y;
    return node;
}

bool convert<glm::vec2>::decode(const Node& node, glm::vec2& rhs)
{
    if (!node.IsMap() || !node["x"] || !node["y"])
        return false;

    rhs.x = node["x"].as<float>();
    rhs.y = node["y"].as<float>();
    return true;
}

Node convert<glm::vec3>::encode(const glm::vec3& rhs)
{
    Node node;
    node["x"] = rhs.x;
    node["y"] = rhs.y;
    node["z"] = rhs.z;
    return node;
}

bool convert<glm::vec3>::decode(const Node& node, glm::vec3& rhs)
{
    if (!node.IsMap() || !node["x"] || !node["y"] || !node["z"])
        return false;

    rhs.x = node["x"].as<float>();
    rhs.y = node["y"].as<float>();
    rhs.z = node["z"].as<float>();
    return true;
}

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access) YAML mapping keys.
Node convert<glm::vec4>::encode(const glm::vec4& rhs)
{
    Node node;
    node["x"] = rhs.x;
    node["y"] = rhs.y;
    node["z"] = rhs.z;
    node["w"] = rhs.w;
    return node;
}

bool convert<glm::vec4>::decode(const Node& node, glm::vec4& rhs)
{
    if (!node.IsMap() || !node["x"] || !node["y"] || !node["z"] || !node["w"])
        return false;

    rhs.x = node["x"].as<float>();
    rhs.y = node["y"].as<float>();
    rhs.z = node["z"].as<float>();
    rhs.w = node["w"].as<float>();
    return true;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

Node convert<glm::quat>::encode(const glm::quat& rhs)
{
    Node node;
    node["x"] = rhs.x;
    node["y"] = rhs.y;
    node["z"] = rhs.z;
    node["w"] = rhs.w;
    return node;
}

bool convert<glm::quat>::decode(const Node& node, glm::quat& rhs)
{
    if (!node.IsMap() || !node["x"] || !node["y"] || !node["z"] || !node["w"])
        return false;

    rhs = glm::quat(
        node["w"].as<float>(),
        node["x"].as<float>(),
        node["y"].as<float>(),
        node["z"].as<float>()
    );

    const float length = glm::length(rhs);
    if (length == 0.0f)
        return false;

    rhs = glm::normalize(rhs);
    return true;
}

}
