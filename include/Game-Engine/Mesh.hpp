/*
 * ---------------------------------------------------
 * Mesh.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/08/14 13:06:07
 * ---------------------------------------------------
 */

#ifndef MESH_HPP
#define MESH_HPP

#include "Game-Engine/AssetHandle.hpp"

#include <Graphics/Buffer.hpp>

#include <glm/glm.hpp>

#include <string>
#include <memory>
#include <vector>

namespace GE
{

struct Material;

struct Vertex
{
    glm::vec3 pos;
    glm::vec2 uv;
    glm::vec3 normal;
    glm::vec4 tangent;
};

struct SubMesh
{
    std::string name;
    std::shared_ptr<gfx::Buffer> vertexBuffer;
    std::shared_ptr<gfx::Buffer> indexBuffer;
    AssetHandle<Material> material;
};

struct Mesh
{
    std::vector<SubMesh> subMeshes;

    void visitAssetHandles(auto&& visit)
    {
        for (auto& subMesh : subMeshes)
            visit(subMesh.material);
    }
};

}

#endif // MESH_HPP
