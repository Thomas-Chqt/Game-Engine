/*
 * ---------------------------------------------------
 * BuiltInPasses.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include "Game-Engine/BuiltInPasses.hpp"

#include "Game-Engine/AssetID.hpp"
#include "Game-Engine/Components.hpp"
#include "Game-Engine/ECSView.hpp"
#include "Game-Engine/Material.hpp"
#include "Game-Engine/Mesh.hpp"
#include "TextureTable.hpp"

#include "shaders/FrameData.slang"
#include "shaders/Light.slang"
#include "shaders/textured.slang"
#include "shaders/skybox.slang"
#include <glm/gtc/matrix_transform.hpp>

#include <Graphics/Buffer.hpp>
#include <Graphics/ParameterBlock.hpp>
#include <Graphics/PassDescriptor.hpp>

#include <glm/glm.hpp>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GE
{

namespace
{

struct PushConstant
{
    uint32_t materialIndex;
    alignas(8) glm::uvec2 entityId;
    alignas(16) glm::mat4x4 modelMatrix;
};

static_assert(sizeof(shader::textured::Material) == 64);
static_assert(offsetof(shader::textured::Material, baseColorTextureIdx) == 44);
static_assert(offsetof(shader::textured::Material, normalTextureIdx) == 56);

static_assert(sizeof(PushConstant) == 80);
static_assert(offsetof(PushConstant, entityId) == 8);
static_assert(offsetof(PushConstant, modelMatrix) == 16);

struct Renderable
{
    glm::mat4x4 modelMatrix;
    uint32_t materialIndex;
    glm::uvec2 entityId;
};

struct BufferPairHash
{
    size_t operator()(const std::pair<std::shared_ptr<gfx::Buffer>, std::shared_ptr<gfx::Buffer>>& buffers) const
    {
        const size_t firstHash = std::hash<std::shared_ptr<gfx::Buffer>>{}(buffers.first);
        const size_t secondHash = std::hash<std::shared_ptr<gfx::Buffer>>{}(buffers.second);
        return firstHash ^ (secondHash << 1);
    }
};

}

TexturedGeometryPass::TexturedGeometryPass(const Scene& scene, glm::mat4 viewProjectionMatrix, glm::vec3 cameraPosition, std::vector<EntityID>* pickingEntities)
    : m_scene(&scene)
    , m_pickingEntities(pickingEntities)
    , m_viewProjectionMatrix(viewProjectionMatrix)
    , m_cameraPosition(cameraPosition)
{
}

void TexturedGeometryPass::record(FrameGraphBuilder& builder) const
{
    ZoneScoped;

    assert(m_scene);
    const Scene& scene = *m_scene;

    uint32_t directionalLightCount = 0;
    uint32_t pointLightCount = 0;
    for (const auto& item : scene.ecsRegistry() | const_ECSView<TransformComponent, LightComponent>())
    {
        switch (item.get<1>().type)
        {
        case LightComponent::Type::directional:
            ++directionalLightCount;
            break;
        case LightComponent::Type::point:
            ++pointLightCount;
            break;
        }
    }

    FrameGraph::BufferRef frameDataBuffer = builder.newConstantBuffer<shader::FrameData>();
    auto& frameData = builder.constantBufferContent<shader::FrameData>(frameDataBuffer);
    frameData.vpMatrix = m_viewProjectionMatrix;
    frameData.cameraPosition = m_cameraPosition;
    frameData.directionalLightCount = static_cast<int>(directionalLightCount);
    frameData.pointLightCount = static_cast<int>(pointLightCount);

    FrameGraph::BufferRef directionalLightsBuffer = builder.newStructuredBuffer<shader::DirectionalLight>(std::max<size_t>(directionalLightCount, 1));
    FrameGraph::BufferRef pointLightsBuffer = builder.newStructuredBuffer<shader::PointLight>(std::max<size_t>(pointLightCount, 1));
    std::span<shader::DirectionalLight> directionalLights = builder.structuredBufferContent<shader::DirectionalLight>(directionalLightsBuffer);
    std::span<shader::PointLight> pointLights = builder.structuredBufferContent<shader::PointLight>(pointLightsBuffer);

    size_t directionalIdx = 0;
    size_t pointIdx = 0;
    for (const auto& [transform, light] : scene.ecsRegistry() | const_ECSView<TransformComponent, LightComponent>())
    {
        switch (light.type)
        {
        case LightComponent::Type::directional:
            directionalLights[directionalIdx++] = {
                .position = transform.worldTransform[3],
                .color = light.color * light.intentsity,
            };
            break;
        case LightComponent::Type::point:
            pointLights[pointIdx++] = {
                .position = transform.worldTransform[3],
                .color = light.color * light.intentsity,
                .attenuation = light.attenuation
            };
            break;
        }
    }

    TracyCZoneN(TexturedGeometryPassRecordRenderables, "TexturedGeometryPass::record renderables", true);

    TracyCZoneN(TracyCZoneN_setup, "TexturedGeometryPass::setup_renderable_record", true);
    std::unordered_map<std::pair<std::shared_ptr<gfx::Buffer>, std::shared_ptr<gfx::Buffer>>, std::vector<Renderable>, BufferPairHash> renderables;
    std::vector<shader::textured::Material> materials;
    std::unordered_map<AssetID, uint32_t> materialIndices;
    auto renderableEntities = scene.ecsRegistry() | const_ECSView<TransformComponent, MeshComponent>();
    auto renderableEntitiesSize = renderables.size();
    renderables.reserve(renderableEntitiesSize);
    materials.reserve(renderableEntitiesSize);
    materialIndices.reserve(renderableEntitiesSize);
    TracyCZoneEnd(TracyCZoneN_setup);

    TracyCZoneN(TracyCZoneN_loop_renderableEntities, "loop_renderableEntities", true);
    uint64_t nextPickingId = 1; // Zero is the background.
    if (m_pickingEntities)
        m_pickingEntities->clear();
    for (const auto& entity : renderableEntities)
    {
        const auto& [transform, meshComponent] = entity;
        assert(meshComponent.mesh.isValid());
        if (meshComponent.mesh.isReady() == false)
            continue;

        const uint64_t pickingId = nextPickingId++;
        if (m_pickingEntities)
            m_pickingEntities->push_back(entity.entityId);
        for (const SubMesh& submesh : meshComponent.mesh.ressource().subMeshes)
        {
            TracyCZoneN(TracyCZoneN_add_material, "add_material", true);
            auto [it, inserted] = materialIndices.try_emplace(submesh.material.id(), static_cast<uint32_t>(materials.size()));
            if (inserted) {
                assert(submesh.material.isValid() && submesh.material.isReady());
                const Material& material = submesh.material.ressource();
                assert(material.baseColorTexture.isValid() && material.baseColorTexture.isReady());
                assert(material.emissiveTexture.isValid() && material.emissiveTexture.isReady());
                assert(material.metallicRoughnessTexture.isValid() && material.metallicRoughnessTexture.isReady());
                assert(material.normalTexture.isValid() && material.normalTexture.isReady());
                materials.push_back(shader::textured::Material{
                    .baseColor = material.baseColor,
                    .emissiveColor = material.emissiveColor,
                    .metallic = material.metallic,
                    .roughness = material.roughness,
                    .baseColorTextureIdx = builder.textureIndex(material.baseColorTexture),
                    .emissiveTextureIdx = builder.textureIndex(material.emissiveTexture),
                    .metallicRoughnessTextureIdx = builder.textureIndex(material.metallicRoughnessTexture),
                    .normalTextureIdx = builder.textureIndex(material.normalTexture),
                });
            }
            TracyCZoneEnd(TracyCZoneN_add_material);

            TracyCZoneN(TracyCZoneN_add_renderable, "add_renderable", true);
            renderables[std::make_pair(submesh.vertexBuffer, submesh.indexBuffer)].push_back(Renderable{
                .modelMatrix = transform.worldTransform,
                .materialIndex = it->second,
                .entityId = {
                    static_cast<uint32_t>(pickingId),
                    static_cast<uint32_t>(pickingId >> 32)
                }
            });
            TracyCZoneEnd(TracyCZoneN_add_renderable);
        }
    }
    TracyCZoneEnd(TracyCZoneN_loop_renderableEntities);

    TracyCZoneN(TracyCZoneN_make_material_gpu_buffer, "make_material_gpu_buffer", true);
    FrameGraph::BufferRef materialsBuffer = builder.newStructuredBuffer<shader::textured::Material>(std::max<size_t>(materials.size(), 1));
    std::ranges::copy(materials, builder.structuredBufferContent<shader::textured::Material>(materialsBuffer).begin());
    TracyCZoneEnd(TracyCZoneN_make_material_gpu_buffer);

    TracyCZoneEnd(TexturedGeometryPassRecordRenderables);

    const FrameGraph::TextureRef colorTexture = builder.texture("backBuffer");
    const FrameGraph::TextureRef entityIdsTexture = builder.texture("viewportEntityIds");
    const FrameGraph::TextureRef depthTexture = builder.texture("depthBuffer");

    FramePass texturedGeometryPass = {
        .colorAttachments = {
            FrameGraph::Attachment{
                .texture = colorTexture,
                .loadAction = gfx::LoadAction::clear,
                .clearValue = gfx::ClearValue::color({ 0.0f, 0.0f, 0.0f, 1.0f })
            },
            FrameGraph::Attachment{
                .texture = entityIdsTexture,
                .loadAction = gfx::LoadAction::clear,
                .clearValue = gfx::ClearValue::uint64(0)
            }
        },
        .depthAttachment = FrameGraph::Attachment{
            .texture = depthTexture,
            .loadAction = gfx::LoadAction::clear,
            .clearValue = gfx::ClearValue::depth(1.0f)
        },
        .execute = [
            frameDataBuffer,
            directionalLightsBuffer,
            pointLightsBuffer,
            materialsBuffer,
            skyboxViewProjection=m_viewProjectionMatrix * glm::translate(glm::mat4(1.0f), m_cameraPosition),
            renderables=std::move(renderables)
        ] (FramePass::ExecuteContext& ctx)
        {
            ZoneScopedN("TexturedGeometryPass::execute");

            if (!renderables.empty())
            {
                std::shared_ptr<gfx::ParameterBlock> frameDataPBlock = ctx.parameterBlockPool.get(ctx.frameDataBlockLayout);
                frameDataPBlock->setBinding(0, ctx.buffer(frameDataBuffer));
                frameDataPBlock->setBinding(1, ctx.buffer(directionalLightsBuffer));
                frameDataPBlock->setBinding(2, ctx.buffer(pointLightsBuffer));

                std::shared_ptr<gfx::ParameterBlock> materialPBlock = ctx.parameterBlockPool.get(ctx.texturedMaterialPBlockLayout);
                materialPBlock->setBinding(0, ctx.buffer(materialsBuffer));

                ctx.commandBuffer.usePipeline(ctx.texturedPipeline);
                ctx.textureTable.bind(ctx.commandBuffer, 0);
                ctx.commandBuffer.setParameterBlock(frameDataPBlock, 1);
                ctx.commandBuffer.setParameterBlock(materialPBlock, 2);
                ctx.commandBuffer.setParameterBlock(ctx.environmentBlock, 3);

                for (auto& [key, value] : renderables)
                {
                    auto& [vertexBuffer, indexBuffer] = key;
                    ctx.commandBuffer.useVertexBuffer(vertexBuffer);
                    for (const Renderable& renderable : value)
                    {
                        PushConstant pc {
                            .materialIndex = renderable.materialIndex,
                            .entityId = renderable.entityId,
                            .modelMatrix = renderable.modelMatrix,
                        };

                        ctx.commandBuffer.setPushConstants(&pc);
                        ctx.commandBuffer.drawIndexedVertices(indexBuffer);
                    }
                }
            }

            shader::skybox::PushConstants skyboxPushConstants{};
            skyboxPushConstants.viewProjection = skyboxViewProjection;
            skyboxPushConstants.exposure = 1.0f;
            ctx.commandBuffer.usePipeline(ctx.skyboxPipeline);
            ctx.commandBuffer.setParameterBlock(ctx.skyboxBlock, 0);
            ctx.commandBuffer.setPushConstants(&skyboxPushConstants);
            ctx.commandBuffer.drawVertices(0, 36);
        }
    };

    builder.addPass(std::move(texturedGeometryPass));
}

} // namespace GE
