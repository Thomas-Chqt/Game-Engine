/*
 * ---------------------------------------------------
 * AssetManager_testCases.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * ---------------------------------------------------
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/BuiltInPasses.hpp"
#include "Game-Engine/FrameGraph.hpp"
#include "Game-Engine/Game.hpp"
#include "Game-Engine/Material.hpp"
#include "Game-Engine/MeshAssetLoader.hpp"
#include "Game-Engine/Renderer.hpp"
#include "Game-Engine/Scene.hpp"
#include "Game-Engine/ScriptLibrary.hpp"
#include "Game-Engine/TextureAssetLoader.hpp"
#include "../src/TextureTable.hpp"
#include "../editor/yaml_convert/convert_project.hpp"

#include <Graphics/Buffer.hpp>
#include <Graphics/CommandBuffer.hpp>
#include <Graphics/CommandBufferPool.hpp>
#include <Graphics/Device.hpp>
#include <Graphics/Drawable.hpp>
#include <Graphics/ParameterBlock.hpp>
#include <Graphics/ParameterBlockLayout.hpp>
#include <Graphics/ParameterBlockPool.hpp>
#include <Graphics/Sampler.hpp>
#include <Graphics/ShaderLib.hpp>
#include <Graphics/Surface.hpp>
#include <Graphics/Swapchain.hpp>
#include <Graphics/Texture.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace GE_tests
{

namespace
{

constexpr uint32_t TEXTURE_TABLE_CAPACITY = 4096;

gfx::Texture::Descriptor testBackBufferDescriptor()
{
    return gfx::Texture::Descriptor{
        .type = gfx::TextureType::texture2d,
        .width = 64,
        .height = 64,
        .pixelFormat = gfx::PixelFormat::BGRA8_unorm,
        .usages = gfx::TextureUsage::colorAttachment,
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    };
}

class MockBuffer final : public gfx::Buffer
{
public:
    explicit MockBuffer(const Descriptor& desc)
        : m_desc(desc)
        , m_bytes(desc.size)
    {
    }

    size_t size() const override { return m_desc.size; }
    gfx::BufferUsages usages() const override { return m_desc.usages; }
    gfx::ResourceStorageMode storageMode() const override { return m_desc.storageMode; }

    void setContent(const void* data, size_t size) override
    {
        if (size > m_bytes.size())
            throw std::runtime_error("buffer overflow in mock buffer");
        std::memcpy(m_bytes.data(), data, size);
    }

protected:
    void* contentVoid() override { return m_bytes.data(); }

private:
    Descriptor m_desc;
    std::vector<std::byte> m_bytes;
};

class TestTexture final : public gfx::Texture
{
public:
    explicit TestTexture(const Descriptor& desc)
        : m_desc(desc)
    {
    }

    gfx::TextureType type() const override { return m_desc.type; }
    uint32_t width() const override { return m_desc.width; }
    uint32_t height() const override { return m_desc.height; }
    uint32_t baseMipLevel() const override { return 0; }
    uint32_t mipLevelCount() const override { return m_desc.mipLevelCount; }
    uint32_t baseArrayLayer() const override { return 0; }
    uint32_t arrayLayerCount() const override { return m_desc.arrayLayerCount; }
    gfx::PixelFormat pixelFormat() const override { return m_desc.pixelFormat; }
    gfx::TextureUsages usages() const override { return m_desc.usages; }
    gfx::ResourceStorageMode storageMode() const override { return m_desc.storageMode; }

#if defined(GFX_IMGUI_ENABLED)
    void initImTextureId() override {}
    std::optional<uint64_t> imTextureId() const override { return std::nullopt; }
#endif

private:
    Descriptor m_desc;
};

class TestDrawable final : public gfx::Drawable
{
public:
    explicit TestDrawable(std::shared_ptr<gfx::Texture> texture)
        : m_texture(std::move(texture))
    {
    }

    std::shared_ptr<gfx::Texture> texture() const override { return m_texture; }

private:
    std::shared_ptr<gfx::Texture> m_texture;
};

class TestSwapchain final : public gfx::Swapchain
{
public:
    explicit TestSwapchain(const Descriptor& desc)
        : m_textureDescriptor{
            .type = gfx::TextureType::texture2d,
            .width = desc.width,
            .height = desc.height,
            .pixelFormat = desc.pixelFormat,
            .usages = gfx::TextureUsage::colorAttachment,
            .storageMode = gfx::ResourceStorageMode::deviceLocal
        }
        , m_drawable(std::make_shared<TestDrawable>(std::make_shared<TestTexture>(m_textureDescriptor)))
    {
    }

    const gfx::Texture::Descriptor& drawablesTextureDescriptor() const override { return m_textureDescriptor; }
    std::shared_ptr<gfx::Drawable> nextDrawable() override { return m_drawable; }

private:
    gfx::Texture::Descriptor m_textureDescriptor;
    std::shared_ptr<gfx::Drawable> m_drawable;
};

class TestSurface final : public gfx::Surface
{
public:
    std::set<gfx::SurfaceFormat> supportedSurfaceFormat(const gfx::Device&) const override
    {
        return {{gfx::PixelFormat::BGRA8_unorm, gfx::ColorSpace::sRGB_nonLinear}};
    }

    std::set<gfx::PresentMode> supportedPresentModes(const gfx::Device&) const override
    {
        return {gfx::PresentMode::fifo};
    }
};

class TestSampler final : public gfx::Sampler
{
};

class TestParameterBlockLayout final : public gfx::ParameterBlockLayout
{
public:
    explicit TestParameterBlockLayout(Descriptor desc)
        : m_desc(std::move(desc))
    {
    }

    const std::vector<gfx::ParameterBlockBinding>& bindings() const override { return m_desc.bindings; }

private:
    Descriptor m_desc;
};

class MockParameterBlock : public gfx::ParameterBlock
{
public:
    MOCK_METHOD(std::shared_ptr<gfx::ParameterBlockLayout>, layout, (), (const, override));
    MOCK_METHOD(void, setBinding, (uint32_t, (const std::shared_ptr<gfx::Buffer>&)), (override));
    MOCK_METHOD(void, setBinding, (uint32_t, (const std::shared_ptr<gfx::Texture>&)), (override));
    MOCK_METHOD(void, setBinding, (uint32_t, uint32_t, (const std::shared_ptr<gfx::Texture>&)), (override));
    MOCK_METHOD(void, setBinding, (uint32_t, uint32_t, std::span<const std::shared_ptr<gfx::Texture>>), (override));
    MOCK_METHOD(void, setBinding, (uint32_t, (const std::shared_ptr<gfx::Sampler>&)), (override));
    MOCK_METHOD(void, clearBinding, (uint32_t, uint32_t), (override));
    MOCK_METHOD(void, clearBinding, (uint32_t, uint32_t, uint32_t), (override));
};

class TestParameterBlockPool final : public gfx::ParameterBlockPool
{
public:
    explicit TestParameterBlockPool(std::shared_ptr<testing::NiceMock<MockParameterBlock>> parameterBlock)
        : m_parameterBlock(std::move(parameterBlock))
    {
    }

    std::shared_ptr<gfx::ParameterBlock> get(const std::shared_ptr<gfx::ParameterBlockLayout>& layout) override
    {
        ON_CALL(*m_parameterBlock, layout()).WillByDefault(testing::Return(layout));
        return m_parameterBlock;
    }
    void reset() override {}

private:
    std::shared_ptr<testing::NiceMock<MockParameterBlock>> m_parameterBlock;
};

class TestShaderFunction final : public gfx::ShaderFunction
{
};

class TestShaderLib final : public gfx::ShaderLib
{
public:
    TestShaderLib()
        : gfx::ShaderLib(emptyShaderPackagePath())
    {
    }

    gfx::ShaderFunction& getFunction(const std::string&) override { return m_function; }

private:
    static std::filesystem::path emptyShaderPackagePath()
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / "ge_test_empty_shader_package.slib";
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write("GFX_SHADER_PACKAGE", 18);
        const uint32_t shaderCount = 0;
        file.write(reinterpret_cast<const char*>(&shaderCount), sizeof(shaderCount)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        return path;
    }

    TestShaderFunction m_function;
};

class TestComputePipeline final : public gfx::ComputePipeline
{
};

class TestComputePassDescriptor final : public gfx::ComputePassDescriptor
{
};

class TestGraphicsPipeline final : public gfx::GraphicsPipeline
{
};

class TestRenderPassDescriptor final : public gfx::RenderPassDescriptor
{
public:
    const std::vector<Attachment>& colorAttachments() const override { return m_colorAttachments; }
    void setColorAttachments(std::vector<Attachment> attachments) override { m_colorAttachments = std::move(attachments); }

    const std::optional<Attachment>& depthAttachment() const override { return m_depthAttachment; }
    void setDepthAttachment(std::optional<Attachment> attachment) override { m_depthAttachment = std::move(attachment); }

private:
    std::vector<Attachment> m_colorAttachments;
    std::optional<Attachment> m_depthAttachment;
};

class TestBlitPassDescriptor final : public gfx::BlitPassDescriptor
{
};

class MockCommandBuffer : public gfx::CommandBuffer
{
public:
    MOCK_METHOD(void, beginRenderPass, (gfx::RenderPassDescriptor&), (override));
    MOCK_METHOD(void, usePipeline, ((const std::shared_ptr<const gfx::Pipeline>&)), (override));
    MOCK_METHOD(void, useVertexBuffer, ((const std::shared_ptr<gfx::Buffer>&)), (override));
    MOCK_METHOD(void, setParameterBlock, ((const std::shared_ptr<const gfx::ParameterBlock>&), uint32_t), (override));
    MOCK_METHOD(void, setPushConstants, (const void*, size_t), (override));
    MOCK_METHOD(void, drawVertices, (uint32_t, uint32_t), (override));
    MOCK_METHOD(void, drawIndexedVertices, ((const std::shared_ptr<gfx::Buffer>&)), (override));
#if defined(GFX_IMGUI_ENABLED)
    MOCK_METHOD(void, imGuiRenderDrawData, (ImDrawData*), (const, override));
#endif
    MOCK_METHOD(void, endRenderPass, (), (override));

    MOCK_METHOD(void, beginComputePass, (gfx::ComputePassDescriptor&), (override));
    MOCK_METHOD(void, dispatchThreadgroups, (uint32_t, uint32_t, uint32_t), (override));
    MOCK_METHOD(void, endComputePass, (), (override));

    MOCK_METHOD(void, beginBlitPass, (gfx::BlitPassDescriptor&), (override));
    MOCK_METHOD(void, copyBufferToBuffer, ((const std::shared_ptr<gfx::Buffer>&), (const std::shared_ptr<gfx::Buffer>&), size_t), (override));
    MOCK_METHOD(void, copyBufferToTexture, ((const std::shared_ptr<gfx::Buffer>&), size_t, (const std::shared_ptr<gfx::Texture>&), uint32_t), (override));
    MOCK_METHOD(void, copyTextureToBuffer, ((const std::shared_ptr<gfx::Texture>&), uint32_t, (const std::shared_ptr<gfx::Buffer>&), size_t), (override));
    MOCK_METHOD(void, generateMipmaps, ((const std::shared_ptr<gfx::Texture>&)), (override));
    MOCK_METHOD(void, endBlitPass, (), (override));
    MOCK_METHOD(void, presentDrawable, ((const std::shared_ptr<gfx::Drawable>&)), (override));
    MOCK_METHOD(void, addSampledTexture, ((const std::shared_ptr<gfx::Texture>&)), (override));
};

class MockCommandBufferPool : public gfx::CommandBufferPool
{
public:
    MOCK_METHOD(std::shared_ptr<gfx::CommandBuffer>, get, (), (override));
    MOCK_METHOD(void, reset, (), (override));
};

class MockDevice : public gfx::Device
{
public:
    MOCK_METHOD(gfx::Backend, backend, (), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::Swapchain>, newSwapchain, (const gfx::Swapchain::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::ShaderLib>, newShaderLib, (const std::filesystem::path&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::ParameterBlockLayout>, newParameterBlockLayout, (const gfx::ParameterBlockLayout::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::GraphicsPipeline>, newGraphicsPipeline, (const gfx::GraphicsPipeline::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::ComputePipeline>, newComputePipeline, (const gfx::ComputePipeline::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::Buffer>, newBuffer, (const gfx::Buffer::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::Texture>, newTexture, (const gfx::Texture::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::Texture>, newTextureView, ((const std::shared_ptr<gfx::Texture>&), (const gfx::Texture::ViewDescriptor&)), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::RenderPassDescriptor>, newRenderPassDescriptor, (), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::BlitPassDescriptor>, newBlitPassDescriptor, (), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::ComputePassDescriptor>, newComputePassDescriptor, (), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::CommandBufferPool>, newCommandBufferPool, (), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::ParameterBlockPool>, newParameterBlockPool, (const gfx::ParameterBlockPool::Descriptor&), (const, override));
    MOCK_METHOD(std::unique_ptr<gfx::Sampler>, newSampler, (const gfx::Sampler::Descriptor&), (const, override));

#if defined(GFX_IMGUI_ENABLED)
    MOCK_METHOD(void, imguiInit, (std::vector<gfx::PixelFormat>, std::optional<gfx::PixelFormat>), (const, override));
    MOCK_METHOD(void, imguiNewFrame, (), (const, override));
    MOCK_METHOD(void, imguiShutdown, (), (override));
#endif

    MOCK_METHOD(void, submitCommandBuffers, ((const std::shared_ptr<gfx::CommandBuffer>&)), (override));
    MOCK_METHOD(void, submitCommandBuffers, ((const std::vector<std::shared_ptr<gfx::CommandBuffer>>&)), (override));
    MOCK_METHOD(void, waitCommandBuffer, (const gfx::CommandBuffer&), (override));
    MOCK_METHOD(void, waitIdle, (), (override));
};

class AssetManagerMockDeviceTest : public ::testing::Test
{
protected:
    AssetManagerMockDeviceTest()
        : m_textureParameterBlock(std::make_shared<testing::NiceMock<MockParameterBlock>>())
        , m_commandBuffer(std::make_shared<testing::NiceMock<MockCommandBuffer>>())
    {
        ON_CALL(m_device, backend()).WillByDefault(testing::Return(gfx::Backend::metal));
        ON_CALL(m_device, newParameterBlockLayout(testing::_)).WillByDefault([](const gfx::ParameterBlockLayout::Descriptor& desc) {
            return std::make_unique<TestParameterBlockLayout>(desc);
        });
        ON_CALL(m_device, newParameterBlockPool(testing::_)).WillByDefault([this](const gfx::ParameterBlockPool::Descriptor& desc) {
            m_parameterBlockPoolDescriptors.push_back(desc);
            return std::make_unique<TestParameterBlockPool>(m_textureParameterBlock);
        });
        ON_CALL(m_device, newSampler(testing::_)).WillByDefault([](const gfx::Sampler::Descriptor&) {
            return std::make_unique<TestSampler>();
        });
        ON_CALL(m_device, newShaderLib(testing::_)).WillByDefault([](const std::filesystem::path&) {
            return std::make_unique<TestShaderLib>();
        });
        ON_CALL(m_device, newGraphicsPipeline(testing::_)).WillByDefault([](const gfx::GraphicsPipeline::Descriptor&) {
            return std::make_unique<TestGraphicsPipeline>();
        });
        ON_CALL(m_device, newComputePipeline(testing::_)).WillByDefault([](const gfx::ComputePipeline::Descriptor&) {
            return std::make_unique<TestComputePipeline>();
        });
        ON_CALL(m_device, newComputePassDescriptor()).WillByDefault([] {
            return std::make_unique<TestComputePassDescriptor>();
        });
        ON_CALL(m_device, newTextureView(testing::_, testing::_)).WillByDefault([](const std::shared_ptr<gfx::Texture>& texture, const gfx::Texture::ViewDescriptor& view) {
            gfx::Texture::Descriptor desc{
                .type = texture->type(),
                .width = texture->width(),
                .height = texture->height(),
                .mipLevelCount = texture->mipLevelCount(),
                .arrayLayerCount = texture->arrayLayerCount(),
                .pixelFormat = texture->pixelFormat(),
                .usages = texture->usages(),
                .storageMode = texture->storageMode()
            };
            desc.type = view.type;
            desc.width = std::max(desc.width >> view.baseMipLevel, 1u);
            desc.height = std::max(desc.height >> view.baseMipLevel, 1u);
            desc.mipLevelCount = view.mipLevelCount;
            desc.arrayLayerCount = view.arrayLayerCount;
            return std::make_unique<TestTexture>(desc);
        });
        ON_CALL(m_device, newBuffer(testing::_)).WillByDefault([](const gfx::Buffer::Descriptor& desc) {
            return std::make_unique<MockBuffer>(desc);
        });
        ON_CALL(m_device, newTexture(testing::_)).WillByDefault([](const gfx::Texture::Descriptor& desc) {
            return std::make_unique<TestTexture>(desc);
        });
        ON_CALL(m_device, newRenderPassDescriptor()).WillByDefault([] {
            return std::make_unique<TestRenderPassDescriptor>();
        });
        ON_CALL(m_device, newBlitPassDescriptor()).WillByDefault([] {
            return std::make_unique<TestBlitPassDescriptor>();
        });
        ON_CALL(m_device, newSwapchain(testing::_)).WillByDefault([](const gfx::Swapchain::Descriptor& desc) {
            return std::make_unique<TestSwapchain>(desc);
        });
        ON_CALL(m_device, newCommandBufferPool()).WillByDefault([this]() {
            auto pool = std::make_unique<testing::NiceMock<MockCommandBufferPool>>();
            m_commandBufferPools.push_back(pool.get());
            ON_CALL(*pool, get()).WillByDefault(testing::Return(m_commandBuffer));
            return pool;
        });
        ON_CALL(*m_commandBuffer, copyBufferToBuffer(testing::_, testing::_, testing::_)).WillByDefault([](const std::shared_ptr<gfx::Buffer>& src, const std::shared_ptr<gfx::Buffer>& dst, size_t size) {
            dst->setContent(src->content<std::byte>(), size);
        });
    }

    testing::NiceMock<MockDevice> m_device;
    std::shared_ptr<testing::NiceMock<MockParameterBlock>> m_textureParameterBlock;
    std::shared_ptr<gfx::ParameterBlockLayout> m_textureParameterBlockLayout;
    std::vector<gfx::ParameterBlockPool::Descriptor> m_parameterBlockPoolDescriptors;
    std::shared_ptr<testing::NiceMock<MockCommandBuffer>> m_commandBuffer;
    std::vector<testing::NiceMock<MockCommandBufferPool>*> m_commandBufferPools;
    GE::ThreadPool m_threadPool{1};

    std::shared_ptr<GE::TextureTable> makeTextureTable()
    {
        m_textureParameterBlockLayout = m_device.newParameterBlockLayout({
            .bindings = {
                { .type = gfx::BindingType::sampler,        .usages = gfx::BindingUsage::fragmentRead },
                { .type = gfx::BindingType::sampledTexture, .usages = gfx::BindingUsage::fragmentRead, .count = TEXTURE_TABLE_CAPACITY },
            }
        });
        ON_CALL(*m_textureParameterBlock, layout()).WillByDefault(testing::Return(m_textureParameterBlockLayout));

        std::unique_ptr<gfx::ParameterBlockPool> textureTableBlockPool = m_device.newParameterBlockPool({
            .maxBindingCount = {
                { gfx::BindingType::sampler, 1 },
                { gfx::BindingType::sampledTexture, TEXTURE_TABLE_CAPACITY },
            },
            .updateAfterBind = true
        });
        std::shared_ptr<gfx::ParameterBlock> textureTableBlock = textureTableBlockPool->get(m_textureParameterBlockLayout);
        textureTableBlock->setBinding(0, std::shared_ptr<gfx::Sampler>(m_device.newSampler(gfx::Sampler::Descriptor{})));

        return std::make_shared<GE::TextureTable>(textureTableBlock.get(), 1);
    }

    std::shared_ptr<GE::TextureTable> attachTextureTable(GE::AssetManager& assetManager)
    {
        std::shared_ptr<GE::TextureTable> textureTable = makeTextureTable();
        assetManager.attachTextureTable(textureTable);
        return textureTable;
    }
};

GE::FrameGraph makeEmptyFrameGraph(GE::Renderer& renderer)
{
    GE::FrameGraphBuilder builder = renderer.newFrameGraphBuilder();
    const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
    builder.setBackBuffer(backBuffer);
    return std::move(builder).build();
}

TEST_F(AssetManagerMockDeviceTest, frameGraphGenericBuffersHaveNoUploadContentAndCanCreateReadbackFutures)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);

    GE::FrameGraphBuilder builder(textureTable.get(), &assetManager);
    const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
    builder.setBackBuffer(backBuffer);

    const GE::FrameGraph::BufferRef uploadBuffer = builder.newConstantBuffer<uint32_t>();
    builder.constantBufferContent<uint32_t>(uploadBuffer) = 42;
    const GE::FrameGraph::BufferRef readbackBuffer = builder.newBuffer({
        .size = sizeof(uint32_t),
        .usages = gfx::BufferUsage::copyDestination,
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });

    std::future<size_t> future = builder.readback(readbackBuffer, [](std::span<std::byte> bytes) {
        return bytes.size();
    });

    GE::FrameGraph frameGraph = std::move(builder).build();

    ASSERT_EQ(frameGraph.buffers.size(), 2u);
    ASSERT_TRUE(frameGraph.buffers.at(uploadBuffer).offset.has_value());
    EXPECT_FALSE(frameGraph.buffers.at(readbackBuffer).offset.has_value());
    ASSERT_EQ(frameGraph.readbacks.size(), 1u);
    ASSERT_NE(frameGraph.readbacks.front(), nullptr);
    EXPECT_EQ(frameGraph.readbacks.front()->buffer, readbackBuffer);
    EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
}

TEST_F(AssetManagerMockDeviceTest, frameGraphBlitPassAddsDeclaredCopyUsages)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);

    GE::FrameGraphBuilder builder(textureTable.get(), &assetManager);
    const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
    builder.setBackBuffer(backBuffer);

    const GE::FrameGraph::BufferRef sourceBuffer = builder.newConstantBuffer<uint32_t>();
    const GE::FrameGraph::BufferRef destinationBuffer = builder.newBuffer({
        .size = sizeof(uint32_t),
        .usages = gfx::BufferUsage{0},
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });
    const GE::FrameGraph::TextureRef sourceTexture = builder.newTexture({
        .type = gfx::TextureType::texture2d,
        .width = 16,
        .height = 16,
        .pixelFormat = gfx::PixelFormat::RGBA8_unorm,
        .usages = gfx::TextureUsage{0},
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    });
    const GE::FrameGraph::TextureRef destinationTexture = builder.newTexture({
        .type = gfx::TextureType::texture2d,
        .width = 16,
        .height = 16,
        .pixelFormat = gfx::PixelFormat::RGBA8_unorm,
        .usages = gfx::TextureUsage{0},
        .storageMode = gfx::ResourceStorageMode::deviceLocal
    });

    builder.addPass(GE::FramePass{
        .kind = GE::FramePass::Kind::blit,
        .copySourceBuffers = {sourceBuffer},
        .copyDestinationBuffers = {destinationBuffer},
        .copySourceTextures = {sourceTexture},
        .copyDestinationTextures = {destinationTexture},
        .execute = [](GE::FramePass::ExecuteContext&) {}
    });

    GE::FrameGraph frameGraph = std::move(builder).build();

    EXPECT_TRUE(frameGraph.buffers.at(sourceBuffer).descriptor.usages & gfx::BufferUsage::copySource);
    EXPECT_TRUE(frameGraph.buffers.at(destinationBuffer).descriptor.usages & gfx::BufferUsage::copyDestination);
    EXPECT_TRUE(frameGraph.textures.at(sourceTexture).descriptor.usages & gfx::TextureUsage::copySource);
    EXPECT_TRUE(frameGraph.textures.at(destinationTexture).descriptor.usages & gfx::TextureUsage::copyDestination);
}

TEST_F(AssetManagerMockDeviceTest, rendererRunsBlitPassOutsideRenderPassAndResolvesReadbackAfterSlotWait)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    TestSurface surface;
    GE::Renderer renderer(&m_device, &assetManager, &surface);
    ASSERT_GE(m_commandBufferPools.size(), GE::maxFrameInFlight);

    GE::FrameGraphBuilder builder = renderer.newFrameGraphBuilder();
    const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
    builder.setBackBuffer(backBuffer);

    const GE::FrameGraph::BufferRef sourceBuffer = builder.newConstantBuffer<uint32_t>();
    builder.constantBufferContent<uint32_t>(sourceBuffer) = 0x12345678u;
    const GE::FrameGraph::BufferRef readbackBuffer = builder.newBuffer({
        .size = sizeof(uint32_t),
        .usages = gfx::BufferUsage{0},
        .storageMode = gfx::ResourceStorageMode::hostVisible
    });

    builder.addPass(GE::FramePass{
        .kind = GE::FramePass::Kind::blit,
        .copySourceBuffers = {sourceBuffer},
        .copyDestinationBuffers = {readbackBuffer},
        .execute = [sourceBuffer, readbackBuffer](GE::FramePass::ExecuteContext& ctx) {
            ctx.commandBuffer.copyBufferToBuffer(ctx.buffer(sourceBuffer), ctx.buffer(readbackBuffer), sizeof(uint32_t));
        }
    });
    auto decodeOffset = std::make_unique<uint32_t>(1);
    std::future<uint32_t> future = builder.readback(readbackBuffer, [decodeOffset = std::move(decodeOffset)](std::span<std::byte> bytes) {
        uint32_t value = 0;
        std::memcpy(&value, bytes.data(), sizeof(value));
        return value + *decodeOffset;
    });

    GE::FrameGraph frameGraph = std::move(builder).build();

    EXPECT_CALL(*m_commandBuffer, beginRenderPass(testing::_)).Times(0);
    {
        testing::InSequence sequence;
        EXPECT_CALL(*m_commandBuffer, beginBlitPass(testing::_)).Times(1);
        EXPECT_CALL(*m_commandBuffer, copyBufferToBuffer(testing::_, testing::_, sizeof(uint32_t)))
            .WillOnce([](const std::shared_ptr<gfx::Buffer>& src, const std::shared_ptr<gfx::Buffer>& dst, size_t size) {
                dst->setContent(src->content<std::byte>(), size);
            });
        EXPECT_CALL(*m_commandBuffer, endBlitPass()).Times(1);
    }

    renderer.renderFrame(std::move(frameGraph));
    EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::timeout);

    bool waited = false;
    EXPECT_CALL(m_device, waitCommandBuffer(testing::_))
        .WillOnce([&](const gfx::CommandBuffer&) {
            waited = true;
            EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
        });
    EXPECT_CALL(*m_commandBufferPools.at(m_commandBufferPools.size() - GE::maxFrameInFlight), reset())
        .WillOnce([&] {
            EXPECT_TRUE(waited);
            EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
        });

    GE::FrameGraph frame1 = makeEmptyFrameGraph(renderer);
    renderer.renderFrame(std::move(frame1));
    GE::FrameGraph frame2 = makeEmptyFrameGraph(renderer);
    renderer.renderFrame(std::move(frame2));
    GE::FrameGraph frame3 = makeEmptyFrameGraph(renderer);
    renderer.renderFrame(std::move(frame3));

    EXPECT_EQ(future.get(), 0x12345679u);
}

TEST_F(AssetManagerMockDeviceTest, rendererLeavesReadbacksPendingOnSubmitFailureUntilShutdown)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    TestSurface surface;
    std::future<uint32_t> future;

    {
        GE::Renderer renderer(&m_device, &assetManager, &surface);
        GE::FrameGraphBuilder builder = renderer.newFrameGraphBuilder();
        const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
        builder.setBackBuffer(backBuffer);
        const GE::FrameGraph::BufferRef readbackBuffer = builder.newBuffer({
            .size = sizeof(uint32_t),
            .usages = gfx::BufferUsage::copyDestination,
            .storageMode = gfx::ResourceStorageMode::hostVisible
        });
        future = builder.readback(readbackBuffer, [](std::span<std::byte>) {
            return 0u;
        });
        GE::FrameGraph frameGraph = std::move(builder).build();

        EXPECT_CALL(m_device, submitCommandBuffers(testing::An<const std::shared_ptr<gfx::CommandBuffer>&>()))
            .WillOnce(testing::Throw(std::runtime_error("submit failed")));

        EXPECT_THROW(renderer.renderFrame(std::move(frameGraph)), std::runtime_error);
        EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
    }

    ASSERT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    EXPECT_THROW(static_cast<void>(future.get()), std::future_error);
}

TEST_F(AssetManagerMockDeviceTest, rendererDestroysUnresolvedReadbacksOnShutdown)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    TestSurface surface;
    std::future<uint32_t> future;

    {
        GE::Renderer renderer(&m_device, &assetManager, &surface);
        GE::FrameGraphBuilder builder = renderer.newFrameGraphBuilder();
        const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
        builder.setBackBuffer(backBuffer);
        const GE::FrameGraph::BufferRef readbackBuffer = builder.newBuffer({
            .size = sizeof(uint32_t),
            .usages = gfx::BufferUsage::copyDestination,
            .storageMode = gfx::ResourceStorageMode::hostVisible
        });
        future = builder.readback(readbackBuffer, [](std::span<std::byte>) {
            return 0u;
        });
        GE::FrameGraph frameGraph = std::move(builder).build();

        renderer.renderFrame(std::move(frameGraph));
        EXPECT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::timeout);
    }

    ASSERT_EQ(future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    EXPECT_THROW(static_cast<void>(future.get()), std::future_error);
}

GE::Scene makeSceneDescriptor(
    std::string name,
    std::initializer_list<std::pair<GE::EntityID, std::vector<GE::ComponentVariant>>> entities = {},
    std::optional<GE::EntityID> activeCameraId = std::nullopt)
{
    GE::Scene descriptor(std::move(name));

    for (const auto& [entityId, components] : entities)
    {
        descriptor.ecsRegistry().registerEntityID(entityId);
        GE::Entity entity{&descriptor.ecsRegistry(), entityId};
        for (const GE::ComponentVariant& component : components)
        {
            std::visit([&]<typename ComponentT>(const ComponentT& value) {
                entity.emplace<ComponentT>(value);
            }, component);
        }
    }

    descriptor.setActiveCamera(activeCameraId);
    return descriptor;
}

std::filesystem::path dummyTexturePath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "dummy_texture.png";
}

std::filesystem::path dummyMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "triangle.gltf";
}

std::filesystem::path transformedDummyMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "triangle_transformed.gltf";
}

std::filesystem::path multiNodeMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "two_triangles.gltf";
}

std::filesystem::path multiPrimitiveMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "two_primitives.gltf";
}

std::filesystem::path noSceneDummyMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "triangle_no_scene.gltf";
}

std::filesystem::path missingPositionDummyMeshPath()
{
    return std::filesystem::path(GE_TEST_RESOURCE_DIR) / "triangle_missing_position.gltf";
}

std::vector<std::byte> readBinaryFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("failed to open file: " + path.string());

    const std::streamsize size = static_cast<std::streamsize>(std::filesystem::file_size(path));
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), size); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    if (!file)
        throw std::runtime_error("failed to read file: " + path.string());
    return bytes;
}

GE::AssetLocation<GE::Mesh> meshLocation(const std::filesystem::path& path, std::size_t meshIndex)
{
    return GE::AssetLocation<GE::Mesh>{
        .containerPath = path,
        .index = meshIndex
    };
}

GE::AssetID materialId(const GE::AssetManager& assets, const std::filesystem::path& path, std::size_t index)
{
    return assets.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Material>{path, index}));
}

TEST_F(AssetManagerMockDeviceTest, locationBackedRegistrationUsesLocationIdentity)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID meshAssetId = assetManager.registerAsset<GE::Mesh>(meshPath.stem().string(), meshPath, 0);
    const GE::AssetLocation<gfx::Texture> textureLocation{meshPath, 0};
    const GE::AssetID embeddedTextureId = assetManager.registerAsset<gfx::Texture>(meshPath.stem().string(), meshPath, 0);

    EXPECT_NE(meshAssetId, embeddedTextureId);
    EXPECT_TRUE(assetManager.isRegistered(GE::VAssetLocation(textureLocation)));
    EXPECT_EQ(assetManager.assetId(GE::VAssetLocation(textureLocation)), embeddedTextureId);
    ASSERT_TRUE(assetManager.assetLocation(embeddedTextureId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(embeddedTextureId)));
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(embeddedTextureId)).containerPath, textureLocation.containerPath);
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(embeddedTextureId)).index, textureLocation.index);

    const GE::AssetID embeddedTextureAgainId = assetManager.registerAsset<gfx::Texture>(meshPath.stem().string(), meshPath, 0);
    EXPECT_EQ(embeddedTextureAgainId, embeddedTextureId);
    EXPECT_EQ(assetManager.assetId(GE::VAssetLocation(textureLocation)), embeddedTextureId);
}

TEST_F(AssetManagerMockDeviceTest, pbrImportSeparatesTextureFormatsAndLoadsMaterialInputs)
{
    const auto path = std::filesystem::path(GE_TEST_RESOURCE_DIR) / "pbr_triangle.gltf";
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(path);
    const GE::AssetLocation<gfx::Texture> colorLocation{path, 0};
    const GE::AssetLocation<gfx::Texture> dataLocation{path, 0, gfx::PixelFormat::RGBA8_unorm};
    const auto colorId = assetManager.assetId(GE::VAssetLocation(colorLocation));
    const auto dataId = assetManager.assetId(GE::VAssetLocation(dataLocation));
    EXPECT_NE(colorId, dataId);
    const auto meshId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{path, 0}));
    EXPECT_THAT(assetManager.assetDependencies(meshId), testing::ElementsAre(materialId(assetManager, path, 0)));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, path, 0)), testing::UnorderedElementsAre(colorId, dataId));
    auto mesh = assetManager.loadAsset<GE::Mesh>(meshId).get();
    const auto& material = *assetManager.getAsset<GE::Material>(mesh->subMeshes.front().material.id);
    EXPECT_EQ(material.baseColor, glm::vec4(0.2f, 0.4f, 0.6f, 1.0f));
    EXPECT_FLOAT_EQ(material.metallic, 0.75f);
    EXPECT_FLOAT_EQ(material.roughness, 0.25f);
    EXPECT_FLOAT_EQ(material.normalScale, 0.5f);
    EXPECT_EQ(material.baseColorTexture.id, colorId);
    EXPECT_EQ(material.emissiveTexture.id, colorId);
    EXPECT_EQ(material.metallicRoughnessTexture.id, dataId);
    EXPECT_EQ(material.normalTexture.id, dataId);
    EXPECT_EQ(material.emissiveColor, glm::vec3(0.1f, 0.2f, 0.3f));
    EXPECT_EQ(assetManager.getAsset<gfx::Texture>(colorId)->pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
    EXPECT_EQ(assetManager.getAsset<gfx::Texture>(dataId)->pixelFormat(), gfx::PixelFormat::RGBA8_unorm);
    EXPECT_EQ(assetManager.assetLoadCount(dataId), 2u);
    mesh.reset();
    assetManager.unloadAsset(meshId);
    EXPECT_FALSE(assetManager.isAssetLoaded(colorId));
    EXPECT_FALSE(assetManager.isAssetLoaded(dataId));
}

TEST_F(AssetManagerMockDeviceTest, pbrImportDefaultsAndBuiltInDefaults)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(dummyMeshPath());
    const auto meshId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{dummyMeshPath(), 0}));
    const auto imported = assetManager.loadAsset<GE::Mesh>(meshId).get();
    const auto& material = *assetManager.getAsset<GE::Material>(imported->subMeshes.front().material.id);
    EXPECT_FLOAT_EQ(material.metallic, 1.0f);
    EXPECT_FLOAT_EQ(material.roughness, 1.0f);
    EXPECT_EQ(material.metallicRoughnessTexture.id, GE::BUILT_IN_WHITE_TEXTURE_ID);
    EXPECT_EQ(material.normalTexture.id, GE::BUILT_IN_NORMAL_TEXTURE_ID);
    const auto cube = assetManager.loadAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID).get();
    EXPECT_FLOAT_EQ(assetManager.getAsset<GE::Material>(cube->subMeshes.front().material.id)->metallic, 0.0f);
    EXPECT_FLOAT_EQ(assetManager.getAsset<GE::Material>(cube->subMeshes.front().material.id)->roughness, 1.0f);
    EXPECT_EQ(assetManager.getAsset<gfx::Texture>(GE::BUILT_IN_NORMAL_TEXTURE_ID)->pixelFormat(), gfx::PixelFormat::RGBA8_unorm);
}

TEST_F(AssetManagerMockDeviceTest, importGltfRegistersMeshesTexturesAndMeshDependencies)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetLocation<GE::Mesh> meshLocation{meshPath, 0};
    const GE::AssetLocation<gfx::Texture> textureLocation{meshPath, 0};

    ASSERT_TRUE(assetManager.isRegistered(GE::VAssetLocation(meshLocation)));
    ASSERT_TRUE(assetManager.isRegistered(GE::VAssetLocation(textureLocation)));

    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(meshLocation));
    const GE::AssetID textureAssetId = assetManager.assetId(GE::VAssetLocation(textureLocation));

    EXPECT_THAT(assetManager.assetDependencies(meshAssetId), testing::ElementsAre(materialId(assetManager, meshPath, 0)));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, meshPath, 0)), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, textureAssetId));
    EXPECT_THAT(assetManager.assetDependencies(textureAssetId) | std::ranges::to<std::vector>(), testing::IsEmpty());
}

TEST_F(AssetManagerMockDeviceTest, importGltfRegistersSeparateMeshIdsWithSelectedDependencies)
{
    const std::filesystem::path meshPath = multiNodeMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetID childMeshAssetId = assetManager.assetId(GE::VAssetLocation(meshLocation(meshPath, 0)));
    const GE::AssetID rootMeshAssetId = assetManager.assetId(GE::VAssetLocation(meshLocation(meshPath, 1)));
    const GE::AssetID firstTextureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 0}));
    const GE::AssetID secondTextureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 1}));

    EXPECT_TRUE(assetManager.isRegistered(GE::VAssetLocation(meshLocation(meshPath, 0))));
    EXPECT_TRUE(assetManager.isRegistered(GE::VAssetLocation(meshLocation(meshPath, 1))));
    EXPECT_THAT(assetManager.assetDependencies(childMeshAssetId), testing::ElementsAre(materialId(assetManager, meshPath, 0)));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, meshPath, 0)), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, firstTextureAssetId));
    EXPECT_THAT(assetManager.assetDependencies(rootMeshAssetId), testing::ElementsAre(materialId(assetManager, meshPath, 1)));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, meshPath, 1)), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, secondTextureAssetId));

    const std::shared_ptr<GE::Mesh> childMesh = assetManager.loadAsset<GE::Mesh>(childMeshAssetId).get();
    const std::shared_ptr<GE::Mesh> rootMesh = assetManager.loadAsset<GE::Mesh>(rootMeshAssetId).get();
    ASSERT_NE(childMesh, nullptr);
    ASSERT_NE(rootMesh, nullptr);
    ASSERT_EQ(childMesh->subMeshes.size(), 1u);
    ASSERT_EQ(rootMesh->subMeshes.size(), 1u);
    EXPECT_EQ(childMesh->subMeshes.front().name, "child_triangle0");
    EXPECT_EQ(rootMesh->subMeshes.front().name, "root_triangle0");
}

TEST_F(AssetManagerMockDeviceTest, meshLoaderCreatesOneSubMeshPerGltfPrimitive)
{
    const std::filesystem::path meshPath = multiPrimitiveMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);
    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(meshLocation(meshPath, 0)));
    const GE::AssetID firstTextureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 0}));
    const GE::AssetID secondTextureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 1}));

    EXPECT_THAT(assetManager.assetDependencies(meshAssetId), testing::UnorderedElementsAre(materialId(assetManager, meshPath, 0), materialId(assetManager, meshPath, 1)));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, meshPath, 0)), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, firstTextureAssetId));
    EXPECT_THAT(assetManager.assetDependencies(materialId(assetManager, meshPath, 1)), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, secondTextureAssetId));

    const std::shared_ptr<GE::Mesh> mesh = assetManager.loadAsset<GE::Mesh>(meshAssetId).get();
    ASSERT_NE(mesh, nullptr);
    ASSERT_EQ(mesh->subMeshes.size(), 2u);
    EXPECT_EQ(mesh->subMeshes[0].name, "two_primitives0");
    EXPECT_EQ(mesh->subMeshes[1].name, "two_primitives1");
}

TEST_F(AssetManagerMockDeviceTest, importGltfReportsOneContainerPathForAllAssetsInTheFile)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    EXPECT_THAT(assetManager.assetContainerPaths(), testing::ElementsAre(meshPath));
}

TEST_F(AssetManagerMockDeviceTest, importGltfMeshLoadAlsoLoadsRegisteredTextureDependencies)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    const GE::AssetID textureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 0}));

    ASSERT_NE(assetManager.loadAsset<GE::Mesh>(meshAssetId).get(), nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assetManager.isAssetLoaded(textureAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 1u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 2u);
    EXPECT_EQ(assetManager.assetLoadCount(textureAssetId), 1u);
}

TEST_F(AssetManagerMockDeviceTest, importGltfMeshWithoutMaterialDependsOnDefaultMaterial)
{
    const std::filesystem::path meshPath = transformedDummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));

    EXPECT_THAT(assetManager.assetDependencies(meshAssetId), testing::ElementsAre(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    EXPECT_THAT(assetManager.assetDependencies(GE::BUILT_IN_DEFAULT_MATERIAL_ID), testing::UnorderedElementsAre(GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID));

    ASSERT_NE(assetManager.loadAsset<GE::Mesh>(meshAssetId).get(), nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 1u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
}

TEST_F(AssetManagerMockDeviceTest, loadingImportedMeshTwiceKeepsTextureDependenciesReferencedAfterOneUnload)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    const GE::AssetID textureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 0}));

    ASSERT_NE(assetManager.loadAsset<GE::Mesh>(meshAssetId).get(), nullptr);
    ASSERT_NE(assetManager.loadAsset<GE::Mesh>(meshAssetId).get(), nullptr);

    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assetManager.isAssetLoaded(textureAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 2u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 2u);
    EXPECT_EQ(assetManager.assetLoadCount(textureAssetId), 1u);

    assetManager.unloadAsset(meshAssetId);

    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assetManager.isAssetLoaded(textureAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 1u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 2u);
    EXPECT_EQ(assetManager.assetLoadCount(textureAssetId), 1u);
}

TEST_F(AssetManagerMockDeviceTest, unloadingImportedMeshAlsoUnloadsItsTextureDependencies)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);

    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    const GE::AssetID textureAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{meshPath, 0}));

    ASSERT_NE(assetManager.loadAsset<GE::Mesh>(meshAssetId).get(), nullptr);
    ASSERT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    ASSERT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    ASSERT_TRUE(assetManager.isAssetLoaded(textureAssetId));
    ASSERT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 2u);
    ASSERT_EQ(assetManager.assetLoadCount(textureAssetId), 1u);

    assetManager.unloadAsset(meshAssetId);

    EXPECT_FALSE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_FALSE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_FALSE(assetManager.isAssetLoaded(textureAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 0u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assetManager.assetLoadCount(textureAssetId), 0u);
}

TEST_F(AssetManagerMockDeviceTest, reportsTextureLoadedStateAndMetadata)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);

    EXPECT_NE(assetId, GE::BUILT_IN_CUBE_ID);
    EXPECT_TRUE(assetManager.isValidAssetId(assetId));
    EXPECT_TRUE(assetManager.assetTypeIs<gfx::Texture>(assetId));
    EXPECT_FALSE(assetManager.isAssetLoaded(assetId));
    EXPECT_EQ(assetManager.assetLoadCount(assetId), 0u);
    EXPECT_EQ(assetManager.assetName(assetId), "dummy_texture");
    ASSERT_TRUE(assetManager.assetLocation(assetId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(assetId)));
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(assetId)).containerPath, texturePath);
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(assetId)).index, 0u);

    const std::shared_ptr<gfx::Texture> texture = assetManager.loadAsset<gfx::Texture>(assetId).get();
    ASSERT_NE(texture, nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(assetId));
    EXPECT_EQ(assetManager.assetLoadCount(assetId), 1u);
    EXPECT_EQ(assetManager.getAsset<gfx::Texture>(assetId), texture);

    assetManager.unloadAsset(assetId);
    EXPECT_FALSE(assetManager.isAssetLoaded(assetId));
    EXPECT_EQ(assetManager.assetLoadCount(assetId), 0u);
}

TEST_F(AssetManagerMockDeviceTest, createsTextureParameterBlockTable)
{
    EXPECT_CALL(*m_textureParameterBlock, setBinding(0u, testing::An<const std::shared_ptr<gfx::Sampler>&>()));

    const std::shared_ptr<GE::TextureTable> textureTable = makeTextureTable();

    ASSERT_NE(textureTable, nullptr);
    const std::shared_ptr<gfx::ParameterBlockLayout> layout = m_textureParameterBlockLayout;
    ASSERT_NE(layout, nullptr);
    ASSERT_EQ(layout->bindings().size(), 2u);
    EXPECT_EQ(layout->bindings().at(0).type, gfx::BindingType::sampler);
    EXPECT_EQ(layout->bindings().at(0).usages, gfx::BindingUsage::fragmentRead);
    EXPECT_EQ(layout->bindings().at(0).count, 1u);
    EXPECT_EQ(layout->bindings().at(1).type, gfx::BindingType::sampledTexture);
    EXPECT_EQ(layout->bindings().at(1).usages, gfx::BindingUsage::fragmentRead);
    EXPECT_EQ(layout->bindings().at(1).count, TEXTURE_TABLE_CAPACITY);

    ASSERT_EQ(m_parameterBlockPoolDescriptors.size(), 1u);
    EXPECT_TRUE(m_parameterBlockPoolDescriptors.front().updateAfterBind);
    EXPECT_THAT(
        m_parameterBlockPoolDescriptors.front().maxBindingCount,
        testing::ElementsAre(
            std::pair<const gfx::BindingType, uint32_t>{gfx::BindingType::sampledTexture, TEXTURE_TABLE_CAPACITY},
            std::pair<const gfx::BindingType, uint32_t>{gfx::BindingType::sampler, 1u}
        )
    );
}

TEST_F(AssetManagerMockDeviceTest, loadingTextureAssignsTextureTableIndex)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);

    uint32_t boundIndex = std::numeric_limits<uint32_t>::max();
    std::shared_ptr<gfx::Texture> boundTexture;
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .WillOnce([&](uint32_t, uint32_t textureIndex, const std::shared_ptr<gfx::Texture>& texture) {
            boundIndex = textureIndex;
            boundTexture = texture;
        });

    const std::shared_ptr<gfx::Texture> texture = assetManager.loadAsset<gfx::Texture>(assetId).get();

    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(boundTexture, texture);
    EXPECT_EQ(textureTable->textureIndex(assetId), boundIndex);

    assetManager.unloadAsset(assetId);
}

TEST_F(AssetManagerMockDeviceTest, unloadingTextureClearsTextureTableIndex)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);

    uint32_t boundIndex = std::numeric_limits<uint32_t>::max();
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .WillOnce([&](uint32_t, uint32_t textureIndex, const std::shared_ptr<gfx::Texture>&) {
            boundIndex = textureIndex;
        });

    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(assetId).get(), nullptr);
    ASSERT_EQ(textureTable->textureIndex(assetId), boundIndex);

    EXPECT_CALL(*m_textureParameterBlock, clearBinding(1u, boundIndex));
    assetManager.unloadAsset(assetId);

    #ifndef NDEBUG
    EXPECT_DEATH({
        [[maybe_unused]] const uint32_t textureIndex = textureTable->textureIndex(assetId);
    }, "");
    #endif
}

TEST_F(AssetManagerMockDeviceTest, failedTextureLoadCanUnloadWithoutClearingTextureTableIndex)
{
    const std::array<std::byte, 4> invalidBytes = {
        std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}
    };

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(
        std::nullopt,
        "invalid_texture",
        std::nullopt,
        std::array<GE::AssetID, 0>{},
        GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, std::span<const std::byte>(invalidBytes))
    );

    EXPECT_ANY_THROW(static_cast<void>(assetManager.loadAsset<gfx::Texture>(assetId).get()));
    EXPECT_CALL(*m_textureParameterBlock, clearBinding(testing::_, testing::_)).Times(0);
    assetManager.unloadAsset(assetId);
}

TEST_F(AssetManagerMockDeviceTest, attachingTextureTableFillsAlreadyLoadedTextures)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);

    const std::shared_ptr<gfx::Texture> texture = assetManager.loadAsset<gfx::Texture>(assetId).get();
    ASSERT_NE(texture, nullptr);

    const std::shared_ptr<GE::TextureTable> textureTable = makeTextureTable();
    uint32_t boundIndex = std::numeric_limits<uint32_t>::max();
    std::shared_ptr<gfx::Texture> boundTexture;
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .WillOnce([&](uint32_t, uint32_t textureIndex, const std::shared_ptr<gfx::Texture>& bound) {
            boundIndex = textureIndex;
            boundTexture = bound;
        });

    assetManager.attachTextureTable(textureTable);

    EXPECT_EQ(boundTexture, texture);
    EXPECT_EQ(textureTable->textureIndex(assetId), boundIndex);

    assetManager.unloadAsset(assetId);
}

TEST_F(AssetManagerMockDeviceTest, expiredTextureTableIsNotWrittenAfterTextureLoad)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);

    {
        const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);
        ASSERT_NE(textureTable, nullptr);
    }

    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .Times(0);
    EXPECT_CALL(*m_textureParameterBlock, clearBinding(testing::_, testing::_)).Times(0);

    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(assetId).get(), nullptr);
    assetManager.unloadAsset(assetId);
}

TEST_F(AssetManagerMockDeviceTest, reloadingTextureCanReuseFreedTextureTableIndex)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);

    std::vector<uint32_t> boundIndices;
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .Times(2)
        .WillRepeatedly([&](uint32_t, uint32_t textureIndex, const std::shared_ptr<gfx::Texture>&) {
            boundIndices.push_back(textureIndex);
        });

    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(assetId).get(), nullptr);
    ASSERT_EQ(boundIndices.size(), 1u);
    const uint32_t firstIndex = boundIndices.at(0);

    EXPECT_CALL(*m_textureParameterBlock, clearBinding(1u, firstIndex)).RetiresOnSaturation();
    assetManager.unloadAsset(assetId);

    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(assetId).get(), nullptr);
    ASSERT_EQ(boundIndices.size(), 2u);
    EXPECT_EQ(boundIndices.at(1), firstIndex);
}

TEST_F(AssetManagerMockDeviceTest, loadedTexturesUseDifferentTextureTableIndices)
{
    const std::array<std::byte, 8> rgbaBytes = {
        std::byte{255}, std::byte{0}, std::byte{0}, std::byte{255},
        std::byte{0}, std::byte{255}, std::byte{0}, std::byte{255}
    };

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const std::shared_ptr<GE::TextureTable> textureTable = attachTextureTable(assetManager);
    const GE::AssetID firstId = assetManager.registerAsset<gfx::Texture>(
        std::nullopt,
        "first_texture",
        std::nullopt,
        std::array<GE::AssetID, 0>{},
        GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, rgbaBytes.data(), 2, 1)
    );
    const GE::AssetID secondId = assetManager.registerAsset<gfx::Texture>(
        std::nullopt,
        "second_texture",
        std::nullopt,
        std::array<GE::AssetID, 0>{},
        GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, rgbaBytes.data(), 2, 1)
    );

    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, testing::_, testing::An<const std::shared_ptr<gfx::Texture>&>()))
        .Times(2);

    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(firstId).get(), nullptr);
    ASSERT_NE(assetManager.loadAsset<gfx::Texture>(secondId).get(), nullptr);

    EXPECT_NE(textureTable->textureIndex(firstId), textureTable->textureIndex(secondId));

    assetManager.unloadAsset(secondId);
    assetManager.unloadAsset(firstId);
}

TEST_F(AssetManagerMockDeviceTest, reportsAssetIdsAndTypesForDebugInspection)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    const std::filesystem::path meshPath = dummyMeshPath();

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID textureAssetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const GE::AssetID meshAssetId = assetManager.registerAsset<GE::Mesh>(meshPath.stem().string(), meshPath);

    EXPECT_THAT(assetManager.assetIds(), testing::UnorderedElementsAre(GE::BUILT_IN_CUBE_ID, GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, GE::BUILT_IN_DEFAULT_MATERIAL_ID, textureAssetId, meshAssetId));
    EXPECT_TRUE(assetManager.assetTypeIs<GE::Mesh>(GE::BUILT_IN_CUBE_ID));
    EXPECT_TRUE(assetManager.assetTypeIs<gfx::Texture>(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assetManager.assetTypeIs<gfx::Texture>(textureAssetId));
    EXPECT_TRUE(assetManager.assetTypeIs<GE::Mesh>(meshAssetId));
    EXPECT_TRUE(assetManager.isRegistered(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{texturePath, 0})));
    EXPECT_TRUE(assetManager.isRegistered(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0})));
    EXPECT_EQ(assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{texturePath, 0})), textureAssetId);
    EXPECT_EQ(assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0})), meshAssetId);
}

TEST_F(AssetManagerMockDeviceTest, importGltfTwiceIsNoOpAndKeepsAssetIdsAndDependenciesStable)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::VAssetLocation meshLocation = GE::AssetLocation<GE::Mesh>{meshPath, 0};
    const GE::VAssetLocation textureLocation = GE::AssetLocation<gfx::Texture>{meshPath, 0};

    assetManager.importGltf(meshPath);

    const GE::AssetID firstMeshAssetId = assetManager.assetId(meshLocation);
    const GE::AssetID firstTextureAssetId = assetManager.assetId(textureLocation);
    const std::vector<GE::AssetID> firstDependencies = assetManager.assetDependencies(firstMeshAssetId) | std::ranges::to<std::vector>();
    const std::vector<GE::AssetID> firstAssetIds = assetManager.assetIds() | std::ranges::to<std::vector>();

    assetManager.importGltf(meshPath);

    EXPECT_EQ(assetManager.assetId(meshLocation), firstMeshAssetId);
    EXPECT_EQ(assetManager.assetId(textureLocation), firstTextureAssetId);
    EXPECT_THAT(assetManager.assetDependencies(firstMeshAssetId) | std::ranges::to<std::vector>(), testing::ElementsAreArray(firstDependencies));
    EXPECT_THAT(assetManager.assetIds(), testing::ElementsAreArray(firstAssetIds));
}

TEST_F(AssetManagerMockDeviceTest, registeringTheSamePathTwiceKeepsTheFirstAssetId)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID firstId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const GE::AssetID secondId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);

    EXPECT_EQ(secondId, firstId);
    EXPECT_EQ(assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{texturePath, 0})), firstId);
}

TEST_F(AssetManagerMockDeviceTest, explicitAssetIdsArePreserved)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID explicitId = 42;
    const std::filesystem::path meshPath = dummyMeshPath();
    const GE::AssetID registeredId = assetManager.registerAsset(
        explicitId,
        texturePath.stem().string(),
        GE::VAssetLocation(GE::AssetLocation<gfx::Texture>{texturePath, 0}),
        std::array<GE::AssetID, 0>{}
    );
    const GE::AssetID autoAssignedMeshId = assetManager.registerAsset<GE::Mesh>(meshPath.stem().string(), meshPath);

    EXPECT_EQ(registeredId, explicitId);
    EXPECT_NE(autoAssignedMeshId, explicitId);
    EXPECT_TRUE(assetManager.isValidAssetId(explicitId));
    ASSERT_TRUE(assetManager.assetLocation(explicitId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(explicitId)));
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(explicitId)).containerPath, texturePath);
}

TEST_F(AssetManagerMockDeviceTest, loaderBackedAssetRegistrationPreservesExplicitNameAndHasNoPath)
{
    const std::array<std::byte, 8> rgbaBytes = {
        std::byte{0xff}, std::byte{0x00}, std::byte{0x00}, std::byte{0xff},
        std::byte{0x00}, std::byte{0xff}, std::byte{0x00}, std::byte{0xff}
    };

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    constexpr GE::AssetID explicitId = 73;
    const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(
        explicitId,
        "generated_texture",
        std::optional<GE::AssetLocation<gfx::Texture>>{},
        std::array<GE::AssetID, 0>{},
        GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, rgbaBytes.data(), 2, 1)
    );

    EXPECT_EQ(assetId, explicitId);
    EXPECT_TRUE(assetManager.isValidAssetId(assetId));
    EXPECT_TRUE(assetManager.assetTypeIs<gfx::Texture>(assetId));
    EXPECT_EQ(assetManager.assetName(assetId), "generated_texture");
    EXPECT_FALSE(assetManager.assetLocation(assetId).has_value());

    const std::shared_ptr<gfx::Texture> texture = assetManager.loadAsset<gfx::Texture>(assetId).get();
    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(texture->width(), 2u);
    EXPECT_EQ(texture->height(), 1u);

    assetManager.unloadAsset(assetId);
}

TEST_F(AssetManagerMockDeviceTest, loaderBackedAssetRegistrationAutoAssignedIdsRemainUnique)
{
    const std::array<std::byte, 8> rgbaBytes = {
        std::byte{0xff}, std::byte{0x00}, std::byte{0x00}, std::byte{0xff},
        std::byte{0x00}, std::byte{0xff}, std::byte{0x00}, std::byte{0xff}
    };

    GE::AssetManager assetManager(&m_device, &m_threadPool);

    std::set<GE::AssetID> registeredAssetIds;
    for (size_t i = 0; i < 8; ++i) {
        const GE::AssetID assetId = assetManager.registerAsset<gfx::Texture>(
            std::nullopt,
            "generated_texture",
            std::optional<GE::AssetLocation<gfx::Texture>>{},
            std::array<GE::AssetID, 0>{},
            GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, rgbaBytes.data(), 2, 1)
        );
        registeredAssetIds.insert(assetId);
        EXPECT_TRUE(assetManager.isValidAssetId(assetId));
        EXPECT_TRUE(assetManager.assetTypeIs<gfx::Texture>(assetId));
        EXPECT_EQ(assetManager.assetName(assetId), "generated_texture");
        EXPECT_FALSE(assetManager.assetLocation(assetId).has_value());
    }

    EXPECT_EQ(registeredAssetIds.size(), 8u);
    EXPECT_FALSE(registeredAssetIds.contains(GE::BUILT_IN_CUBE_ID));
    EXPECT_FALSE(registeredAssetIds.contains(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, loadAssetsLoadsEveryAssetInTheRange)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID textureAssetId = assetManager.registerAsset<gfx::Texture>(texturePath.stem().string(), texturePath);
    const auto assetIds = std::to_array<GE::AssetID>({ GE::BUILT_IN_CUBE_ID, textureAssetId });

    assetManager.loadAssets(assetIds).get();

    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assetManager.isAssetLoaded(textureAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    EXPECT_EQ(assetManager.assetLoadCount(textureAssetId), 1u);

    assetManager.unloadAssets(assetIds);
}

TEST_F(AssetManagerMockDeviceTest, meshAssetLoadsFromFileAndPreservesPathMetadata)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);
    const GE::AssetID meshAssetId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));

    const std::shared_ptr<GE::Mesh> mesh = assetManager.loadAsset<GE::Mesh>(meshAssetId).get();
    ASSERT_NE(mesh, nullptr);
    ASSERT_EQ(mesh->subMeshes.size(), 1u);
    EXPECT_EQ(mesh->subMeshes.front().name, "triangle0");
    ASSERT_NE(mesh->subMeshes.front().vertexBuffer, nullptr);
    ASSERT_NE(mesh->subMeshes.front().indexBuffer, nullptr);
    ASSERT_EQ(mesh->subMeshes.front().vertexBuffer->size(), sizeof(GE::Vertex) * 3);
    ASSERT_EQ(mesh->subMeshes.front().indexBuffer->size(), sizeof(uint32_t) * 3);
    const GE::Vertex* vertices = mesh->subMeshes.front().vertexBuffer->content<GE::Vertex>();
    const uint32_t* indices = mesh->subMeshes.front().indexBuffer->content<uint32_t>();
    ASSERT_NE(vertices, nullptr);
    ASSERT_NE(indices, nullptr);
    EXPECT_FLOAT_EQ(vertices[0].uv.x, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].uv.y, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].normal.x, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].normal.y, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].normal.z, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].tangent.x, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].tangent.y, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].tangent.z, 0.0f);
    EXPECT_FLOAT_EQ(vertices[0].tangent.w, 0.0f);
    EXPECT_EQ(indices[0], 0u);
    EXPECT_EQ(indices[1], 1u);
    EXPECT_EQ(indices[2], 2u);
    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_EQ(assetManager.assetName(meshAssetId), "triangle");
    ASSERT_TRUE(assetManager.assetLocation(meshAssetId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)));
    EXPECT_EQ(std::get<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)).containerPath, meshPath);
    EXPECT_EQ(std::get<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)).index, 0u);

    assetManager.unloadAsset(meshAssetId);
    EXPECT_FALSE(assetManager.isAssetLoaded(meshAssetId));
}

TEST_F(AssetManagerMockDeviceTest, transformedMeshAssetLoadsMeshGeometryWithoutNodeTransforms)
{
    const std::filesystem::path meshPath = transformedDummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);
    const auto meshId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    auto lease = GE::AssetLease(&assetManager, meshId);
    lease.completion().get();
    const auto mesh = assetManager.getAsset<GE::Mesh>(meshId);

    ASSERT_NE(mesh, nullptr);
    ASSERT_EQ(mesh->subMeshes.size(), 1u);
    ASSERT_TRUE(mesh->subMeshes.front().material.lease);
    const auto material = assetManager.getAsset<GE::Material>(mesh->subMeshes.front().material.id);
    EXPECT_EQ(material->baseColorTexture.id, GE::BUILT_IN_WHITE_TEXTURE_ID);
    EXPECT_FLOAT_EQ(material->baseColor.r, 1.0f);
    EXPECT_FLOAT_EQ(material->baseColor.g, 1.0f);
    EXPECT_FLOAT_EQ(material->baseColor.b, 1.0f);
    EXPECT_FLOAT_EQ(material->baseColor.a, 1.0f);
}

TEST_F(AssetManagerMockDeviceTest, meshLoaderLoadsMeshIdWithoutScenes)
{
    const std::filesystem::path meshPath = noSceneDummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);
    const auto meshId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    auto lease = GE::AssetLease(&assetManager, meshId);
    lease.completion().get();
    const auto mesh = assetManager.getAsset<GE::Mesh>(meshId);

    ASSERT_NE(mesh, nullptr);
    ASSERT_EQ(mesh->subMeshes.size(), 1u);
}

TEST_F(AssetManagerMockDeviceTest, meshLoaderThrowsWhenPositionAccessorIsMissing)
{
    const std::filesystem::path meshPath = missingPositionDummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    assetManager.importGltf(meshPath);
    const auto meshId = assetManager.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}));
    auto lease = GE::AssetLease(&assetManager, meshId);
    EXPECT_THROW(lease.completion().get(), std::runtime_error);
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsEncodedImageBytes)
{
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    const std::vector<std::byte> encodedBytes = readBinaryFile(texturePath);
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::AssetLoader<gfx::Texture> fileLoader(&m_device, &assetManager, GE::AssetLocation<gfx::Texture>{texturePath, 0});
    GE::AssetLoader<gfx::Texture> encodedLoader(&m_device, nullptr, std::span<const std::byte>(encodedBytes));

    const std::shared_ptr<gfx::Texture> fileTexture = fileLoader.load(*m_commandBuffer);
    const std::shared_ptr<gfx::Texture> encodedTexture = encodedLoader.load(*m_commandBuffer);

    ASSERT_NE(fileTexture, nullptr);
    ASSERT_NE(encodedTexture, nullptr);
    EXPECT_EQ(encodedTexture->width(), fileTexture->width());
    EXPECT_EQ(encodedTexture->height(), fileTexture->height());
    EXPECT_EQ(encodedTexture->pixelFormat(), fileTexture->pixelFormat());
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsGltfContainerTextureIndex)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    const std::filesystem::path texturePath = dummyTexturePath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));
    ASSERT_TRUE(std::filesystem::is_regular_file(texturePath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetLocation<gfx::Texture> textureLocation{meshPath, 0};
    const GE::AssetID textureAssetId = assetManager.registerAsset<gfx::Texture>(meshPath.stem().string(), meshPath, 0);

    const std::shared_ptr<gfx::Texture> texture = assetManager.loadAsset<gfx::Texture>(textureAssetId).get();
    const std::shared_ptr<gfx::Texture> fileTexture = GE::AssetLoader<gfx::Texture>(&m_device, &assetManager, GE::AssetLocation<gfx::Texture>{texturePath, 0}).load(*m_commandBuffer);

    ASSERT_NE(texture, nullptr);
    ASSERT_NE(fileTexture, nullptr);
    EXPECT_EQ(texture->width(), fileTexture->width());
    EXPECT_EQ(texture->height(), fileTexture->height());
    ASSERT_TRUE(assetManager.assetLocation(textureAssetId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(textureAssetId)));
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(textureAssetId)).containerPath, textureLocation.containerPath);
    EXPECT_EQ(std::get<GE::AssetLocation<gfx::Texture>>(*assetManager.assetLocation(textureAssetId)).index, textureLocation.index);
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsRawPixelBytes)
{
    const std::array<std::byte, 8> rgbaBytes = {
        std::byte{0xff}, std::byte{0x00}, std::byte{0x00}, std::byte{0xff},
        std::byte{0x00}, std::byte{0xff}, std::byte{0x00}, std::byte{0xff}
    };

    GE::AssetLoader<gfx::Texture> loader(&m_device, nullptr, rgbaBytes.data(), 2, 1);
    const std::shared_ptr<gfx::Texture> texture = loader.load(*m_commandBuffer);

    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(texture->width(), 2u);
    EXPECT_EQ(texture->height(), 1u);
    EXPECT_EQ(texture->pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsFlatColorTexture)
{
    GE::AssetLoader<gfx::Texture> loader(&m_device, nullptr, glm::vec4(1.0f));
    const std::shared_ptr<gfx::Texture> texture = loader.load(*m_commandBuffer);

    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(texture->width(), 2u);
    EXPECT_EQ(texture->height(), 2u);
    EXPECT_EQ(texture->pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
}

const auto sceneEntity1 = *GE::EntityID::from_string("00000000-0000-4000-8000-000000000001");
const auto sceneEntity2 = *GE::EntityID::from_string("00000000-0000-4000-8000-000000000002");

TEST_F(AssetManagerMockDeviceTest, activeCameraCanBeAbsentSetAndCleared)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::Scene scene = makeSceneDescriptor("scene");
    EXPECT_FALSE(scene.activeCamera().has_value());

    const auto camera = scene.newEntity("camera");
    scene.setActiveCamera(camera.entityId);
    ASSERT_TRUE(scene.activeCamera().has_value());
    EXPECT_EQ(scene.activeCamera()->entityId, camera.entityId);
    EXPECT_EQ(scene.activeCamera()->registry, &scene.ecsRegistry());

    const auto& constScene = scene;
    static_assert(std::is_same_v<decltype(constScene.activeCamera()), std::optional<GE::const_Entity>>);
    EXPECT_EQ(constScene.activeCamera()->entityId, camera.entityId);
    scene.setActiveCamera(std::nullopt);
    EXPECT_FALSE(scene.activeCamera().has_value());
}

TEST_F(AssetManagerMockDeviceTest, loadingSceneAssetsAcquiresMeshLeases)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::Scene scene = makeSceneDescriptor("test_scene", {
        { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
        completion.get();

    ASSERT_NE(assetManager.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
}

TEST_F(AssetManagerMockDeviceTest, sceneDestructionReleasesMeshLeases)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    {
        GE::Scene scene = makeSceneDescriptor("test_scene", {
            { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
        });
        for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
            completion.get();

        ASSERT_NE(assetManager.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
        EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
        EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    }

    EXPECT_FALSE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, loadingSceneAssetsCountsDuplicateMeshReferences)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::Scene scene = makeSceneDescriptor("test_scene", {
        { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } },
        { sceneEntity2, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
        completion.get();

    ASSERT_NE(assetManager.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
}

TEST_F(AssetManagerMockDeviceTest, sceneLoadsPreRegisteredMeshAssetsByExplicitId)
{
    const std::filesystem::path meshPath = dummyMeshPath();
    ASSERT_TRUE(std::filesystem::is_regular_file(meshPath));

    GE::AssetManager assetManager(&m_device, &m_threadPool);
    const GE::AssetID textureAssetId = assetManager.registerAsset<gfx::Texture>(meshPath.stem().string(), meshPath, 0);
    const GE::AssetID materialAssetId = assetManager.registerAsset(
        GE::AssetID{76}, "material", GE::VAssetLocation(GE::AssetLocation<GE::Material>{meshPath, 0}),
        std::array{textureAssetId, GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID}
    );
    const GE::AssetID meshAssetId = assetManager.registerAsset(
        GE::AssetID{77},
        meshPath.stem().string(),
        GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{meshPath, 0}),
        std::array{materialAssetId}
    );
    GE::Scene scene = makeSceneDescriptor("scene", {
        { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = meshAssetId}} } }
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
        completion.get();

    EXPECT_EQ(meshAssetId, 77u);
    EXPECT_TRUE(assetManager.isValidAssetId(meshAssetId));
    ASSERT_NE(assetManager.getAsset<GE::Mesh>(meshAssetId), nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(meshAssetId));
    EXPECT_EQ(assetManager.assetLoadCount(meshAssetId), 1u);
    ASSERT_TRUE(assetManager.assetLocation(meshAssetId).has_value());
    ASSERT_TRUE(std::holds_alternative<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)));
    EXPECT_EQ(std::get<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)).containerPath, meshPath);
    EXPECT_EQ(std::get<GE::AssetLocation<GE::Mesh>>(*assetManager.assetLocation(meshAssetId)).index, 0u);
}

TEST_F(AssetManagerMockDeviceTest, gameInsertsSceneWithoutReplacingRoot)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::Game game(GE::Game::Descriptor{
        .assetManager = &assetManager,
        .inputContext = {},
        .scenes = {
            makeSceneDescriptor("first"),
            makeSceneDescriptor("second", {
                { sceneEntity2, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
            })
        },
        .rootScene = makeSceneDescriptor("first"),
        .scriptLibrary = nullptr
    });

    EXPECT_EQ(game.rootScene().name(), "first");
    EXPECT_FALSE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));

    game.insertScene("second");
    ASSERT_NE(assetManager.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);

    EXPECT_EQ(game.rootScene().name(), "first");
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
}

TEST_F(AssetManagerMockDeviceTest, gameStartsFromIndependentRootAndDoesNotModifyReusableScenes)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    const auto source = makeSceneDescriptor("source", {
        {sceneEntity1, {GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}}}}
    });
    GE::Scene root("root");
    root.insert(source);
    root.insert(source);
    root.newEntity("root-only");
    {
        GE::Game game(GE::Game::Descriptor{
            .assetManager = &assets,
            .inputContext = {},
            .scenes = {source},
            .rootScene = root,
            .scriptLibrary = nullptr
        });
        EXPECT_EQ(game.rootScene().name(), "root");
        EXPECT_EQ(game.rootScene().ecsRegistry().entityCount(), 3u);
        EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
        game.insertScene("source");
        game.insertScene("source");
        EXPECT_EQ(game.rootScene().ecsRegistry().entityCount(), 5u);
        EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 4u);
        game.setRootScene("source");
        EXPECT_EQ(game.rootScene().ecsRegistry().entityCount(), 1u);
        EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    }
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
    EXPECT_EQ(root.ecsRegistry().entityCount(), 3u);
    EXPECT_EQ(source.ecsRegistry().entityCount(), 1u);
    EXPECT_FALSE(source.ecsRegistry().get<GE::MeshComponent>(sceneEntity1).mesh.lease);
}

TEST_F(AssetManagerMockDeviceTest, gameRootReplacementReleasesPreviousAssets)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::Game game(GE::Game::Descriptor{
        .assetManager = &assetManager,
        .inputContext = {},
        .scenes = {
            makeSceneDescriptor("first", {
                { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
            }),
            makeSceneDescriptor("second")
        },
        .rootScene = makeSceneDescriptor("first", {
            { sceneEntity1, { GE::MeshComponent{GE::AssetHandle{.id = GE::BUILT_IN_CUBE_ID}} } }
        }),
        .scriptLibrary = nullptr
    });

    ASSERT_NE(assetManager.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
    EXPECT_TRUE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);

    game.setRootScene("second");

    EXPECT_EQ(game.rootScene().name(), "second");

    EXPECT_FALSE(assetManager.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, gameCompositionCreatesAndReleasesIndependentScriptInstances)
{
    GE::AssetManager assetManager(&m_device, &m_threadPool);
    GE::ScriptLibrary scriptLibrary(GE_TEST_SCRIPT_LIB);
    std::weak_ptr<GE::Script> finalInstance;
    {
        GE::Game game(GE::Game::Descriptor{
            .assetManager = &assetManager,
            .inputContext = {},
            .scenes = {
                makeSceneDescriptor("first", {{sceneEntity1, {
                    GE::TransformComponent{},
                    GE::ScriptComponent{.name = "TestScript", .parameters = {{"speed", 7.0f}}}
                }}}),
                makeSceneDescriptor("second")
            },
            .rootScene = makeSceneDescriptor("first", {{sceneEntity1, {
                GE::TransformComponent{},
                GE::ScriptComponent{.name = "TestScript", .parameters = {{"speed", 7.0f}}}
            }}}),
            .scriptLibrary = &scriptLibrary
        });
        auto first = game.rootScene().ecsRegistry().get<GE::ScriptComponent>(sceneEntity1).instance;
        ASSERT_NE(first, nullptr);
        std::weak_ptr<GE::Script> firstInstance = first;
        game.inputContext().addInput("action", GE::ActionInput{});
        game.inputContext().setInputCallback<GE::ActionInput>("action", [] {});
        const auto ids = game.insertScene("first");
        auto inserted = game.rootScene().ecsRegistry().get<GE::ScriptComponent>(ids.at(sceneEntity1)).instance;
        ASSERT_NE(inserted, nullptr);
        EXPECT_NE(first, inserted);
        std::weak_ptr<GE::Script> insertedInstance = inserted;
        first.reset();
        inserted.reset();
        game.setRootScene("second");
        EXPECT_FALSE(std::get<GE::ActionInput>(game.inputContext().inputs().at("action")).callback);
        EXPECT_TRUE(firstInstance.expired());
        EXPECT_TRUE(insertedInstance.expired());
        EXPECT_EQ(game.rootScene().name(), "second");
        game.setRootScene("first");
        finalInstance = game.rootScene().ecsRegistry().get<GE::ScriptComponent>(sceneEntity1).instance;
        EXPECT_FALSE(finalInstance.expired());
    }
    EXPECT_TRUE(finalInstance.expired());
}

TEST_F(AssetManagerMockDeviceTest, leaseCopiesRetainAndMovesTransferOwnership)
{
    static_assert(std::is_aggregate_v<GE::AssetHandle>);
    static_assert(std::is_nothrow_move_constructible_v<GE::AssetHandle>);
    static_assert(std::is_nothrow_move_assignable_v<GE::AssetHandle>);
    GE::AssetManager assets(&m_device, &m_threadPool);
    GE::AssetHandle handle{GE::BUILT_IN_CUBE_ID, GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID)};
    handle.lease.completion().get();
    const auto material = GE::BUILT_IN_DEFAULT_MATERIAL_ID;
    EXPECT_EQ(assets.assetLoadCount(material), 1u);
    auto copy = handle;
    EXPECT_EQ(assets.assetLoadCount(handle.id), 2u);
    EXPECT_EQ(assets.assetLoadCount(material), 1u);
    auto moved = std::move(copy);
    EXPECT_FALSE(copy.lease);
    EXPECT_EQ(assets.assetLoadCount(handle.id), 2u);
    copy = moved;
    EXPECT_EQ(assets.assetLoadCount(handle.id), 3u);
    moved = std::move(copy);
    EXPECT_FALSE(copy.lease);
    EXPECT_EQ(assets.assetLoadCount(handle.id), 2u);
    handle.lease = {};
    EXPECT_TRUE(assets.isAssetLoaded(moved.id));
    moved.lease = {};
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(material), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_NORMAL_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, finalLeaseWaitsForPendingLoadBeforeRelease)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    std::promise<void> resume;
    auto wait = resume.get_future();
    auto blocker = m_threadPool.submit([&] { wait.get(); });
    auto lease = GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID);
    auto released = std::async(std::launch::async, [lease = std::move(lease)]() mutable { lease = {}; });
    EXPECT_EQ(released.wait_for(std::chrono::milliseconds(0)), std::future_status::timeout);
    resume.set_value();
    blocker.get();
    released.get();
    EXPECT_FALSE(assets.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_DEFAULT_MATERIAL_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, failedDependencyPropagatesAndReleasesEntireChainOnOneWorker)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    EXPECT_CALL(m_device, newTexture(testing::_))
        .WillOnce(testing::Throw(std::runtime_error("texture creation failed")))
        .WillRepeatedly([](const gfx::Texture::Descriptor& desc) { return std::make_unique<TestTexture>(desc); });
    auto lease = GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID);
    EXPECT_THROW(lease.completion().get(), std::runtime_error);
    lease = {};
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_DEFAULT_MATERIAL_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_NORMAL_TEXTURE_ID), 0u);
    auto retry = GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID);
    EXPECT_NO_THROW(retry.completion().get());
}

TEST_F(AssetManagerMockDeviceTest, snapshotsStayPassiveWhileSceneCopiesRetainAssets)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    GE::Scene root("root");
    auto mesh = root.newEntity("mesh");
    mesh.emplace<GE::MeshComponent>();
    for (auto& completion : GE::loadEntityAssets(root.ecsRegistry(), assets))
        completion.get();
    std::vector<GE::Scene> stored;
    stored.push_back(root.snapshot());
    EXPECT_FALSE(stored.front().ecsRegistry().get<GE::MeshComponent>(mesh.entityId).mesh.lease);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    auto copy = root;
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    stored.clear();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    auto moved = std::move(copy);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    root.ecsRegistry().deleteEntityID(mesh.entityId);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    moved.ecsRegistry().get<GE::MeshComponent>(mesh.entityId).mesh.lease = {};
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, insertingStoredSceneTwiceOwnsIndependentReferences)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    std::vector<GE::Scene> stored;
    stored.emplace_back("source");
    auto source = stored.front().newEntity("mesh");
    source.emplace<GE::MeshComponent>();
    GE::Scene root("root");
    const auto first = root.insert(stored.front());
    const auto second = root.insert(stored.front());
    for (auto& completion : GE::loadEntityAssets(root.ecsRegistry(), assets))
        completion.get();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    const auto firstId = first.at(source.entityId);
    const auto secondId = second.at(source.entityId);
    stored.clear();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    root.ecsRegistry().deleteEntityID(firstId);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_TRUE(root.ecsRegistry().get<GE::MeshComponent>(secondId).mesh.lease);
    root.ecsRegistry().deleteEntityID(secondId);
    EXPECT_FALSE(assets.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
}

TEST_F(AssetManagerMockDeviceTest, retainedMeshKeepsMaterialAndTexturesAliveAfterLeaseRelease)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    auto lease = GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID);
    lease.completion().get();
    auto mesh = assets.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID);
    lease = {};
    EXPECT_FALSE(assets.isAssetLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_TRUE(assets.isAssetLoaded(mesh->subMeshes.front().material.id));
    EXPECT_TRUE(assets.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    mesh.reset();
    EXPECT_FALSE(assets.isAssetLoaded(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    EXPECT_FALSE(assets.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, defaultMaterialsBelongToTheirOwnManager)
{
    GE::AssetManager first(&m_device, &m_threadPool);
    GE::AssetManager second(&m_device, &m_threadPool);
    auto firstLease = GE::AssetLease(&first, GE::BUILT_IN_CUBE_ID);
    auto secondLease = GE::AssetLease(&second, GE::BUILT_IN_CUBE_ID);
    firstLease.completion().get();
    secondLease.completion().get();
    EXPECT_NE(first.getAsset<GE::Material>(GE::BUILT_IN_DEFAULT_MATERIAL_ID), second.getAsset<GE::Material>(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    firstLease = {};
    EXPECT_FALSE(first.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(second.isAssetLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, archetypeChangesTransferMeshLeasesWithoutChangingCounts)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    GE::Scene scene("scene");
    auto entity = scene.newEntity("mesh");
    entity.emplace<GE::MeshComponent>(GE::AssetHandle{GE::BUILT_IN_CUBE_ID, GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID)});
    entity.get<GE::MeshComponent>().mesh.lease.completion().get();
    entity.emplace<GE::TransformComponent>();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::NameComponent>();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::TransformComponent>();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::MeshComponent>();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, distinctMeshesShareOneMaterialAndItsTextureLeases)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    const auto material = GE::BUILT_IN_DEFAULT_MATERIAL_ID;
    const auto otherMesh = assets.registerAsset<GE::Mesh>(std::nullopt, "other_cube", std::nullopt,
        std::array{material}, GE::AssetLoader<GE::Mesh>(&m_device, &assets, GE::BuiltInMesh::cube));
    auto first = GE::AssetLease(&assets, GE::BUILT_IN_CUBE_ID);
    auto second = GE::AssetLease(&assets, otherMesh);
    first.completion().get();
    second.completion().get();
    EXPECT_EQ(assets.getAsset<GE::Mesh>(GE::BUILT_IN_CUBE_ID)->subMeshes.front().material.id, material);
    EXPECT_EQ(assets.getAsset<GE::Mesh>(otherMesh)->subMeshes.front().material.id, material);
    EXPECT_EQ(assets.assetLoadCount(material), 2u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    first = {};
    EXPECT_EQ(assets.assetLoadCount(material), 1u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    second = {};
    EXPECT_EQ(assets.assetLoadCount(material), 0u);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, rawLoadAndUnloadAdjustCountsIndependentlyOfLeases)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    auto first = assets.loadAsset(GE::BUILT_IN_CUBE_ID);
    auto second = assets.loadAsset(GE::BUILT_IN_CUBE_ID);
    first.get();
    second.get();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    first = {};
    second = {};
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    {
        GE::AssetLease lease(&assets, GE::BUILT_IN_CUBE_ID);
        EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 3u);
        assets.unloadAsset(GE::BUILT_IN_CUBE_ID);
        EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
    }
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    assets.unloadAsset(GE::BUILT_IN_CUBE_ID);
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, entityAssetLoadingAcceptsAnOptionalSubsetAndDoesNotAcquireTwice)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    GE::Scene scene("scene");
    auto first = scene.newEntity("first");
    first.emplace<GE::MeshComponent>();
    auto second = scene.newEntity("second");
    second.emplace<GE::MeshComponent>();
    EXPECT_TRUE(GE::loadEntityAssets(scene.ecsRegistry(), assets, std::span<const GE::EntityID>{}).empty());
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 0u);
    const std::array ids{first.entityId};
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets, std::span<const GE::EntityID>(ids)))
        completion.get();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_FALSE(second.get<GE::MeshComponent>().mesh.lease);
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets))
        completion.get();
    EXPECT_EQ(assets.assetLoadCount(GE::BUILT_IN_CUBE_ID), 2u);
}

TEST_F(AssetManagerMockDeviceTest, renderPassPropagatesTheMeshLeaseFailure)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    const auto path = missingPositionDummyMeshPath();
    assets.importGltf(path);
    const auto id = assets.assetId(GE::VAssetLocation(GE::AssetLocation<GE::Mesh>{path, 0}));
    GE::Scene scene("scene");
    auto entity = scene.newEntity("mesh");
    entity.emplace<GE::TransformComponent>();
    entity.emplace<GE::MeshComponent>(GE::AssetHandle{id, GE::AssetLease(&assets, id)});
    EXPECT_THROW(entity.get<GE::MeshComponent>().mesh.lease.completion().get(), std::runtime_error);
    const auto textureTable = attachTextureTable(assets);
    GE::FrameGraphBuilder builder(textureTable.get(), &assets);
    builder.newTexture("backBuffer", {64, 64}, gfx::PixelFormat::BGRA8_unorm);
    builder.newTexture("viewportEntityIds", {64, 64}, gfx::PixelFormat::RG32Uint);
    builder.newTexture("depthBuffer", {64, 64}, gfx::PixelFormat::Depth32Float);
    const GE::TexturedGeometryPass pass(scene, glm::mat4(1.0f), glm::vec3(0.0f));
    EXPECT_THROW(pass.record(builder), std::runtime_error);
}

TEST_F(AssetManagerMockDeviceTest, exampleProjectLoadsUsingItsSavedDependencyGraph)
{
    GE::AssetManager assets(&m_device, &m_threadPool);
    const auto root = std::filesystem::path(GE_TEST_RESOURCE_DIR).parent_path().parent_path();
    auto project = YAML::LoadFile((root / "examples/project1/project1.geproj").string()).as<GE_Editor::Project>();
    for (auto& [name, location, id, dependencies] : project.registeredAssets) {
        std::visit([&](auto& value) { value.containerPath = root / value.containerPath; }, location);
        assets.registerAsset(id, name, location, dependencies);
    }
    for (auto& scene : project.scenes) {
        for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets))
            completion.get();
        for (auto [mesh] : scene.ecsRegistry() | GE::ECSView<GE::MeshComponent>())
            EXPECT_TRUE(assets.isAssetLoaded(mesh.mesh.id));
    }
}

} // namespace

} // namespace GE_tests
