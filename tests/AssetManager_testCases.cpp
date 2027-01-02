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
#include "Game-Engine/GltfImporter.hpp"
#include "Game-Engine/Material.hpp"
#include "Game-Engine/Renderer.hpp"
#include "Game-Engine/Scene.hpp"
#include "Game-Engine/ScriptLibrary.hpp"
#include "Game-Engine/AssetSource.hpp"
#include "../src/AssetContainerCache.hpp"
#include "../src/GltfAssetContainer.hpp"
#include "../src/TextureLoader.hpp"
#include "../src/TextureTable.hpp"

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
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <ranges>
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
    static const std::filesystem::path& emptyShaderPackagePath()
    {
        struct EmptyShaderPackage
        {
            std::filesystem::path path = std::filesystem::temp_directory_path()
                / ("ge_test_empty_shader_package_" + uuids::to_string(uuids::uuid_system_generator{}()) + ".slib");

            EmptyShaderPackage()
            {
                std::ofstream file(path, std::ios::binary);
                file.write("GFX_SHADER_PACKAGE", 18);
                const uint32_t shaderCount = 0;
                file.write(reinterpret_cast<const char*>(&shaderCount), sizeof(shaderCount)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            }

            ~EmptyShaderPackage()
            {
                std::error_code error;
                std::filesystem::remove(path, error);
            }
        };
        static const EmptyShaderPackage package;
        return package.path;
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
            {
                std::scoped_lock lock(m_commandBufferPoolsMutex);
                m_commandBufferPools.push_back(pool.get());
            }
            ON_CALL(*pool, get()).WillByDefault(testing::Return(m_commandBuffer));
            return pool;
        });
        ON_CALL(*m_commandBuffer, copyBufferToBuffer(testing::_, testing::_, testing::_)).WillByDefault([](const std::shared_ptr<gfx::Buffer>& src, const std::shared_ptr<gfx::Buffer>& dst, size_t size) {
            dst->setContent(src->content<std::byte>(), size);
        });
    }

    testing::NiceMock<MockDevice> m_device;
    std::shared_ptr<testing::NiceMock<MockParameterBlock>> m_textureParameterBlock;
    std::vector<gfx::ParameterBlockPool::Descriptor> m_parameterBlockPoolDescriptors;
    std::shared_ptr<testing::NiceMock<MockCommandBuffer>> m_commandBuffer;
    std::vector<testing::NiceMock<MockCommandBufferPool>*> m_commandBufferPools;
    std::mutex m_commandBufferPoolsMutex;
    GE::ThreadPool m_threadPool{1};
};

GE::FrameGraph makeEmptyFrameGraph()
{
    GE::FrameGraphBuilder builder;
    const GE::FrameGraph::TextureRef backBuffer = builder.newTexture(testBackBufferDescriptor());
    builder.setBackBuffer(backBuffer);
    return std::move(builder).build();
}

TEST_F(AssetManagerMockDeviceTest, frameGraphGenericBuffersHaveNoUploadContentAndCanCreateReadbackFutures)
{
    GE::FrameGraphBuilder builder;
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
    GE::FrameGraphBuilder builder;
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
    TestSurface surface;
    GE::TextureTable textureTable(m_device);
    GE::Renderer renderer(m_device, surface, textureTable);
    ASSERT_GE(m_commandBufferPools.size(), GE::maxFrameInFlight);

    GE::FrameGraphBuilder builder;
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

    GE::FrameGraph frame1 = makeEmptyFrameGraph();
    renderer.renderFrame(std::move(frame1));
    GE::FrameGraph frame2 = makeEmptyFrameGraph();
    renderer.renderFrame(std::move(frame2));
    GE::FrameGraph frame3 = makeEmptyFrameGraph();
    renderer.renderFrame(std::move(frame3));

    EXPECT_EQ(future.get(), 0x12345679u);
}

TEST_F(AssetManagerMockDeviceTest, rendererLeavesReadbacksPendingOnSubmitFailureUntilShutdown)
{
    TestSurface surface;
    std::future<uint32_t> future;

    {
        GE::TextureTable textureTable(m_device);
        GE::Renderer renderer(m_device, surface, textureTable);
        GE::FrameGraphBuilder builder;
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
    TestSurface surface;
    std::future<uint32_t> future;

    {
        GE::TextureTable textureTable(m_device);
        GE::Renderer renderer(m_device, surface, textureTable);
        GE::FrameGraphBuilder builder;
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

struct AssetTestContext
{
    AssetTestContext(gfx::Device& device, GE::ThreadPool& threads)
        : textures(device)
        , manager(threads, device, containers, registry, textures)
    {
    }

    void importGltf(const std::filesystem::path& path)
    {
        auto [imported, scene] = GE::GltfImporter(containers, path).extract();
        registry.insert(std::move(imported));
    }

    GE::AssetContainerCache containers;
    GE::AssetRegistry registry;
    GE::TextureTable textures;
    GE::AssetManager manager;
};

GE::AssetID assetNamed(const GE::AssetRegistry& registry, GE::AssetType type, std::string_view name)
{
    const auto& records = registry.records();
    const auto it = std::ranges::find_if(records, [&](const auto& asset) {
        return asset.second->type() == type && asset.second->assetName() == name;
    });
    if (it == records.end())
        throw std::runtime_error("asset missing from test fixture: " + std::string(name));
    return it->first;
}

TEST_F(AssetManagerMockDeviceTest, pbrImportSeparatesTextureFormatsAndLoadsMaterialInputs)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(std::filesystem::path(GE_TEST_RESOURCE_DIR) / "pbr_triangle.gltf");
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto& material = mesh.ressource().subMeshes.front().material.ressource();
    EXPECT_EQ(material.baseColor, glm::vec4(0.2f, 0.4f, 0.6f, 1.0f));
    EXPECT_FLOAT_EQ(material.metallic, 0.75f);
    EXPECT_FLOAT_EQ(material.roughness, 0.25f);
    EXPECT_EQ(material.emissiveColor, glm::vec3(0.1f, 0.2f, 0.3f));

    const auto colorId = material.baseColorTexture.id();
    const auto dataId = material.normalTexture.id();
    EXPECT_NE(colorId, dataId);
    EXPECT_EQ(material.emissiveTexture.id(), colorId);
    EXPECT_EQ(material.metallicRoughnessTexture.id(), dataId);
    EXPECT_EQ(material.baseColorTexture.ressource().pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
    EXPECT_EQ(material.normalTexture.ressource().pixelFormat(), gfx::PixelFormat::RGBA8_unorm);
    EXPECT_EQ(assets.refCount(dataId), 2u);

    mesh = {};
    EXPECT_FALSE(assets.isLoaded(colorId));
    EXPECT_FALSE(assets.isLoaded(dataId));
}

TEST_F(AssetManagerMockDeviceTest, pbrImportDefaultsAndBuiltInDefaults)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto& material = mesh.ressource().subMeshes.front().material.ressource();
    EXPECT_FLOAT_EQ(material.metallic, 1.0f);
    EXPECT_FLOAT_EQ(material.roughness, 1.0f);
    EXPECT_EQ(material.metallicRoughnessTexture.id(), GE::BUILT_IN_WHITE_TEXTURE_ID);
    EXPECT_EQ(material.normalTexture.id(), GE::BUILT_IN_NORMAL_TEXTURE_ID);

    GE::AssetHandle<GE::Mesh> cube(GE::BUILT_IN_CUBE_ID, assets);
    cube.completion().get();
    const auto& defaultMaterial = cube.ressource().subMeshes.front().material.ressource();
    EXPECT_FLOAT_EQ(defaultMaterial.metallic, 0.0f);
    EXPECT_FLOAT_EQ(defaultMaterial.roughness, 1.0f);
    EXPECT_EQ(defaultMaterial.normalTexture.ressource().pixelFormat(), gfx::PixelFormat::RGBA8_unorm);
}

TEST_F(AssetManagerMockDeviceTest, importGltfRegistersMeshesTexturesAndMeshDependencies)
{
    AssetTestContext context(m_device, m_threadPool);
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    const auto materialId = assetNamed(context.registry, GE::AssetType::material, "triangle#material0");
    const auto textureId = assetNamed(context.registry, GE::AssetType::texture, "triangle#texture0");

    EXPECT_THAT(context.registry.get(meshId).dependencies() | std::ranges::to<std::vector>(), testing::ElementsAre(materialId));
    EXPECT_THAT(context.registry.get(materialId).dependencies() | std::ranges::to<std::vector>(), testing::ElementsAre(
        textureId, GE::BUILT_IN_WHITE_TEXTURE_ID, GE::BUILT_IN_NORMAL_TEXTURE_ID, GE::BUILT_IN_WHITE_TEXTURE_ID
    ));
    EXPECT_EQ(context.registry.get(textureId).dependencyCount(), 0u);
}

TEST_F(AssetManagerMockDeviceTest, importGltfRegistersSeparateMeshIdsWithSelectedDependencies)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(multiNodeMeshPath());
    GE::AssetHandle<GE::Mesh> child(assetNamed(context.registry, GE::AssetType::mesh, "child_triangle"), assets);
    GE::AssetHandle<GE::Mesh> root(assetNamed(context.registry, GE::AssetType::mesh, "root_triangle"), assets);
    child.completion().get();
    root.completion().get();

    ASSERT_EQ(child.ressource().subMeshes.size(), 1u);
    ASSERT_EQ(root.ressource().subMeshes.size(), 1u);
    const auto& childSubmesh = child.ressource().subMeshes.front();
    const auto& rootSubmesh = root.ressource().subMeshes.front();
    EXPECT_EQ(childSubmesh.name, "child_triangle0");
    EXPECT_EQ(rootSubmesh.name, "root_triangle0");
    EXPECT_NE(childSubmesh.material.id(), rootSubmesh.material.id());
    EXPECT_NE(childSubmesh.material.ressource().baseColorTexture.id(), rootSubmesh.material.ressource().baseColorTexture.id());
}

TEST_F(AssetManagerMockDeviceTest, meshLoaderCreatesOneSubMeshPerGltfPrimitive)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(multiPrimitiveMeshPath());
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "two_primitives");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto& subMeshes = mesh.ressource().subMeshes;
    ASSERT_EQ(subMeshes.size(), 2u);
    EXPECT_EQ(subMeshes[0].name, "two_primitives0");
    EXPECT_EQ(subMeshes[1].name, "two_primitives1");
    EXPECT_NE(subMeshes[0].material.id(), subMeshes[1].material.id());
}

TEST_F(AssetManagerMockDeviceTest, containerCacheReusesLiveSourceContainer)
{
    GE::AssetContainerCache containers;
    const auto path = multiNodeMeshPath();
    const auto first = containers.acquire<GE::GltfAssetContainer>(path);
    const auto second = containers.acquire<GE::GltfAssetContainer>(path);
    EXPECT_EQ(first, second);
}

TEST_F(AssetManagerMockDeviceTest, importGltfMeshLoadAlsoLoadsRegisteredTextureDependencies)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto textureId = assetNamed(context.registry, GE::AssetType::texture, "triangle#texture0");
    EXPECT_TRUE(assets.isLoaded(meshId));
    EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(meshId), 1u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 2u);
    EXPECT_EQ(assets.refCount(textureId), 1u);
}

TEST_F(AssetManagerMockDeviceTest, importGltfMeshWithoutMaterialDependsOnDefaultMaterial)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(transformedDummyMeshPath());
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    EXPECT_THAT(context.registry.get(meshId).dependencies() | std::ranges::to<std::vector>(), testing::ElementsAre(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    EXPECT_EQ(mesh.ressource().subMeshes.front().material.id(), GE::BUILT_IN_DEFAULT_MATERIAL_ID);
    EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
}

TEST_F(AssetManagerMockDeviceTest, loadingImportedMeshTwiceKeepsTextureDependenciesReferencedAfterOneUnload)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    auto second = mesh;
    const auto textureId = assetNamed(context.registry, GE::AssetType::texture, "triangle#texture0");
    EXPECT_EQ(assets.refCount(meshId), 2u);
    EXPECT_EQ(assets.refCount(textureId), 1u);
    mesh = {};
    EXPECT_TRUE(assets.isLoaded(meshId));
    EXPECT_TRUE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(meshId), 1u);
    EXPECT_EQ(assets.refCount(textureId), 1u);
}

TEST_F(AssetManagerMockDeviceTest, unloadingImportedMeshAlsoUnloadsItsTextureDependencies)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto textureId = assetNamed(context.registry, GE::AssetType::texture, "triangle#texture0");
    ASSERT_TRUE(assets.isLoaded(textureId));

    mesh = {};

    EXPECT_FALSE(assets.isLoaded(meshId));
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_FALSE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(meshId), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assets.refCount(textureId), 0u);
}

TEST_F(AssetManagerMockDeviceTest, reportsTextureLoadedStateAndMetadata)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto textureId = context.registry.registerAsset("dummy_texture", GE::FileTextureSource{
        .path = dummyTexturePath(), .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    const auto& record = context.registry.get(textureId);
    EXPECT_EQ(record.type(), GE::AssetType::texture);
    EXPECT_EQ(record.assetName(), "dummy_texture");
    EXPECT_FALSE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(textureId), 0u);

    auto texture = GE::AssetHandle<gfx::Texture>(textureId, assets);
    texture.completion().get();
    EXPECT_TRUE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(textureId), 1u);

    texture = {};
    EXPECT_FALSE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(textureId), 0u);
}

TEST_F(AssetManagerMockDeviceTest, createsTextureParameterBlockTable)
{
    EXPECT_CALL(*m_textureParameterBlock, setBinding(0u, testing::An<const std::shared_ptr<gfx::Sampler>&>()));

    const GE::TextureTable textureTable(m_device);

    const std::shared_ptr<gfx::ParameterBlockLayout> layout = textureTable.layout();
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

TEST_F(AssetManagerMockDeviceTest, textureTableReusesSlotsAfterClearingTheirBindings)
{
    GE::TextureTable textureTable(m_device);
    auto descriptor = testBackBufferDescriptor();
    descriptor.usages = gfx::TextureUsage::shaderRead;
    const std::shared_ptr<gfx::Texture> texture = m_device.newTexture(descriptor);
    const std::shared_ptr<gfx::Texture> replacement = m_device.newTexture(descriptor);

    testing::InSequence sequence;
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, 0u, texture));
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, 1u, replacement));
    EXPECT_CALL(*m_textureParameterBlock, clearBinding(1u, 0u));
    EXPECT_CALL(*m_textureParameterBlock, setBinding(1u, 0u, replacement));

    const uint32_t slot = textureTable.addTexture(texture);
    EXPECT_NE(textureTable.addTexture(replacement), slot);
    textureTable.removeTexture(slot);
    EXPECT_EQ(textureTable.addTexture(replacement), slot);
}

TEST_F(AssetManagerMockDeviceTest, reportsAssetIdsAndTypesForDebugInspection)
{
    AssetTestContext context(m_device, m_threadPool);
    const auto textureId = context.registry.registerAsset("dummy_texture", GE::FileTextureSource{
        .path = dummyTexturePath(), .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    EXPECT_EQ(context.registry.records().size(), 5u);
    EXPECT_EQ(context.registry.get(GE::BUILT_IN_CUBE_ID).type(), GE::AssetType::mesh);
    EXPECT_EQ(context.registry.get(GE::BUILT_IN_WHITE_TEXTURE_ID).type(), GE::AssetType::texture);
    EXPECT_EQ(context.registry.get(GE::BUILT_IN_NORMAL_TEXTURE_ID).type(), GE::AssetType::texture);
    EXPECT_EQ(context.registry.get(GE::BUILT_IN_DEFAULT_MATERIAL_ID).type(), GE::AssetType::material);
    EXPECT_EQ(context.registry.get(textureId).type(), GE::AssetType::texture);
}

TEST_F(AssetManagerMockDeviceTest, explicitAssetIdsArePreserved)
{
    AssetTestContext context(m_device, m_threadPool);
    const auto explicitId = *GE::AssetID::from_string("00000000-0000-4000-8000-000000000042");
    context.registry.registerAsset(explicitId, "explicit_texture", GE::FileTextureSource{
        .path = dummyTexturePath(), .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    const auto& record = context.registry.get(explicitId);
    EXPECT_EQ(record.type(), GE::AssetType::texture);
    EXPECT_EQ(record.assetName(), "explicit_texture");
}

TEST(AssetRegistryTest, meshSourcePreservesOrderedAndRepeatedMaterialIDs)
{
    GE::AssetRegistry registry;
    const auto otherMaterial = uuids::uuid_system_generator{}();
    const std::vector materials{
        GE::BUILT_IN_DEFAULT_MATERIAL_ID, otherMaterial, GE::BUILT_IN_DEFAULT_MATERIAL_ID
    };
    const auto id = registry.registerAsset("mesh", GE::GltfMeshSource{
        .path = dummyMeshPath(), .index = 2, .primitiveMaterials = materials
    });
    const auto& record = registry.get(id);
    ASSERT_EQ(record.dependencyCount(), materials.size());
    for (std::size_t i = 0; i < materials.size(); ++i)
        EXPECT_EQ(record.dependency(i), materials[i]);
    const auto source = record.source();
    ASSERT_TRUE(source.has_value());
    const auto* mesh = std::get_if<GE::GltfMeshSource>(&*source);
    ASSERT_NE(mesh, nullptr);
    EXPECT_EQ(mesh->path, dummyMeshPath());
    EXPECT_EQ(mesh->index, 2u);
    EXPECT_EQ(mesh->primitiveMaterials, materials);
}

TEST(AssetRegistryTest, materialSourcePreservesFactorsAndNamedTextureSlots)
{
    GE::AssetRegistry registry;
    const auto newId = [] { return uuids::uuid_system_generator{}(); };
    const GE::MaterialSource material{
        .baseColor = {0.1f, 0.2f, 0.3f, 0.4f},
        .baseColorTexture = newId(),
        .metallic = 0.25f,
        .roughness = 0.75f,
        .metallicRoughnessTexture = newId(),
        .normalTexture = newId(),
        .emissiveColor = {0.5f, 0.25f, 0.125f},
        .emissiveTexture = newId()
    };
    const auto id = newId();
    registry.registerAsset(id, "material", material);
    const auto source = registry.get(id).source();
    ASSERT_TRUE(source.has_value());
    const auto* restored = std::get_if<GE::MaterialSource>(&*source);
    ASSERT_NE(restored, nullptr);
    EXPECT_EQ(restored->baseColor, material.baseColor);
    EXPECT_EQ(restored->metallic, material.metallic);
    EXPECT_EQ(restored->roughness, material.roughness);
    EXPECT_EQ(restored->emissiveColor, material.emissiveColor);
    EXPECT_EQ(restored->baseColorTexture, material.baseColorTexture);
    EXPECT_EQ(restored->metallicRoughnessTexture, material.metallicRoughnessTexture);
    EXPECT_EQ(restored->normalTexture, material.normalTexture);
    EXPECT_EQ(restored->emissiveTexture, material.emissiveTexture);
}

TEST(GltfImporterTest, namesImportedScenesFromGltfOrFilename)
{
    GE::AssetContainerCache containers;
    const auto named = std::filesystem::path(GE_TEST_RESOURCE_DIR) / "pbr_triangle.gltf";
    EXPECT_EQ(GE::GltfImporter(containers, named).scene().name(), "PBR preview");
    EXPECT_EQ(GE::GltfImporter(containers, dummyMeshPath()).scene().name(), "triangle");
    EXPECT_EQ(GE::GltfImporter(containers, noSceneDummyMeshPath()).scene().name(), "triangle_no_scene");
}

TEST(GltfImporterTest, rejectsTruncatedEmbeddedBufferBeforeMeshLoading)
{
    GE::AssetContainerCache containers;
    const auto path = std::filesystem::path(GE_TEST_RESOURCE_DIR) / "triangle_truncated.gltf";
    EXPECT_THROW(GE::GltfImporter(containers, path), std::runtime_error);
}

TEST_F(AssetManagerMockDeviceTest, loadsMultipleIndependentAssets)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto textureId = context.registry.registerAsset("dummy_texture", GE::FileTextureSource{
        .path = dummyTexturePath(), .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    GE::AssetHandle<GE::Mesh> cube(GE::BUILT_IN_CUBE_ID, assets);
    GE::AssetHandle<gfx::Texture> texture(textureId, assets);
    cube.completion().get();
    texture.completion().get();

    EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(assets.isLoaded(textureId));
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    EXPECT_EQ(assets.refCount(textureId), 1u);
}

TEST_F(AssetManagerMockDeviceTest, meshAssetLoadsFromFile)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = dummyMeshPath();
    context.importGltf(path);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto* resource = &mesh.ressource();
    ASSERT_EQ(resource->subMeshes.size(), 1u);
    EXPECT_EQ(resource->subMeshes.front().name, "triangle0");
    ASSERT_NE(resource->subMeshes.front().vertexBuffer, nullptr);
    ASSERT_NE(resource->subMeshes.front().indexBuffer, nullptr);
    ASSERT_EQ(resource->subMeshes.front().vertexBuffer->size(), sizeof(GE::Vertex) * 3);
    ASSERT_EQ(resource->subMeshes.front().indexBuffer->size(), sizeof(uint32_t) * 3);
    const GE::Vertex* vertices = resource->subMeshes.front().vertexBuffer->content<GE::Vertex>();
    const uint32_t* indices = resource->subMeshes.front().indexBuffer->content<uint32_t>();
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
    EXPECT_EQ(context.registry.get(meshId).assetName(), "triangle");
    mesh = {};
    EXPECT_FALSE(assets.isLoaded(meshId));
}

TEST_F(AssetManagerMockDeviceTest, transformedMeshAssetLoadsMeshGeometryWithoutNodeTransforms)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(transformedDummyMeshPath());
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    const auto& subMeshes = mesh.ressource().subMeshes;
    ASSERT_EQ(subMeshes.size(), 1u);
    const auto& material = subMeshes.front().material.ressource();
    EXPECT_EQ(material.baseColorTexture.id(), GE::BUILT_IN_WHITE_TEXTURE_ID);
    EXPECT_EQ(material.baseColor, glm::vec4(1.0f));
}

TEST_F(AssetManagerMockDeviceTest, importGltfRegistersOnlyNodeReferencedMeshesWithoutScenes)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto builtInCount = context.registry.records().size();
    context.importGltf(noSceneDummyMeshPath());
    EXPECT_EQ(context.registry.records().size(), builtInCount + 1);
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    mesh.completion().get();
    EXPECT_EQ(mesh.ressource().subMeshes.size(), 1u);
}

TEST_F(AssetManagerMockDeviceTest, meshLoaderThrowsWhenPositionAccessorIsMissing)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    context.importGltf(missingPositionDummyMeshPath());
    const auto meshId = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::AssetHandle<GE::Mesh> mesh(meshId, assets);
    EXPECT_THROW(mesh.completion().get(), std::runtime_error);
}

TEST_F(AssetManagerMockDeviceTest, fileTextureLoaderDecodesImage)
{
    GE::AssetContainerCache containers;
    GE::FileTextureLoader loader(dummyTexturePath(), gfx::PixelFormat::RGBA8_sRGB);
    const auto texture = loader.load(containers, m_device, *m_commandBuffer, {});
    ASSERT_NE(texture, nullptr);
    EXPECT_GT(texture->width(), 0u);
    EXPECT_GT(texture->height(), 0u);
    EXPECT_EQ(texture->pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsGltfContainerTextureIndex)
{
    GE::AssetContainerCache containers;
    const auto texture = GE::GltfTextureLoader(dummyMeshPath(), 0, gfx::PixelFormat::RGBA8_sRGB)
        .load(containers, m_device, *m_commandBuffer, {});
    const auto fileTexture = GE::FileTextureLoader(dummyTexturePath(), gfx::PixelFormat::RGBA8_sRGB)
        .load(containers, m_device, *m_commandBuffer, {});
    ASSERT_NE(texture, nullptr);
    ASSERT_NE(fileTexture, nullptr);
    EXPECT_EQ(texture->width(), fileTexture->width());
    EXPECT_EQ(texture->height(), fileTexture->height());
}

TEST_F(AssetManagerMockDeviceTest, flatColorTextureLoaderUploadsRgbaBytes)
{
    GE::AssetContainerCache containers;
    EXPECT_CALL(*m_commandBuffer, copyBufferToTexture(testing::_, 0u, testing::_, 0u))
        .WillOnce([](const std::shared_ptr<gfx::Buffer>& buffer, size_t, const std::shared_ptr<gfx::Texture>&, uint32_t) {
            const auto bytes = std::span(buffer->content<std::byte>(), buffer->size());
            EXPECT_EQ(bytes.size(), 16u);
            for (std::size_t i = 0; i < bytes.size(); i += 4) {
                EXPECT_EQ(bytes[i], std::byte{255});
                EXPECT_EQ(bytes[i + 1], std::byte{0});
                EXPECT_EQ(bytes[i + 2], std::byte{0});
                EXPECT_EQ(bytes[i + 3], std::byte{255});
            }
        });
    GE::FlatColorTextureLoader(glm::vec4(1.0f, 0.0f, 0.0f, 1.0f), gfx::PixelFormat::RGBA8_sRGB)
        .load(containers, m_device, *m_commandBuffer, {});
}

TEST_F(AssetManagerMockDeviceTest, textureLoaderSupportsFlatColorTexture)
{
    GE::AssetContainerCache containers;
    GE::FlatColorTextureLoader loader(glm::vec4(1.0f), gfx::PixelFormat::RGBA8_sRGB);
    const auto texture = loader.load(containers, m_device, *m_commandBuffer, {});
    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(texture->width(), 2u);
    EXPECT_EQ(texture->height(), 2u);
    EXPECT_EQ(texture->pixelFormat(), gfx::PixelFormat::RGBA8_sRGB);
}

const auto sceneEntity1 = *GE::EntityID::from_string("00000000-0000-4000-8000-000000000001");
const auto sceneEntity2 = *GE::EntityID::from_string("00000000-0000-4000-8000-000000000002");

TEST_F(AssetManagerMockDeviceTest, activeCameraCanBeAbsentSetAndCleared)
{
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
    AssetTestContext context(m_device, m_threadPool);
    auto& assetManager = context.manager;
    GE::Scene scene = makeSceneDescriptor("test_scene", {
        { sceneEntity1, { GE::MeshComponent{GE::AssetHandle<GE::Mesh>()} } }
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
        completion.get();

    ASSERT_NE(assetManager.getRessource<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
    EXPECT_TRUE(assetManager.isLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.refCount(GE::BUILT_IN_CUBE_ID), 1u);
}

TEST_F(AssetManagerMockDeviceTest, sceneDestructionReleasesMeshLeases)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assetManager = context.manager;
    {
        GE::Scene scene = makeSceneDescriptor("test_scene", {
            { sceneEntity1, { GE::MeshComponent{GE::AssetHandle<GE::Mesh>()} } }
        });
        for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
            completion.get();

        ASSERT_NE(assetManager.getRessource<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
        EXPECT_TRUE(assetManager.isLoaded(GE::BUILT_IN_CUBE_ID));
        EXPECT_EQ(assetManager.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    }

    EXPECT_FALSE(assetManager.isLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assetManager.refCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, loadingSceneAssetsCountsDuplicateMeshReferences)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assetManager = context.manager;
    GE::Scene scene = makeSceneDescriptor("test_scene", {
        { sceneEntity1, { GE::MeshComponent{GE::AssetHandle<GE::Mesh>()} } },
        { sceneEntity2, { GE::MeshComponent{GE::AssetHandle<GE::Mesh>()} } }
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assetManager))
        completion.get();

    ASSERT_NE(assetManager.getRessource<GE::Mesh>(GE::BUILT_IN_CUBE_ID), nullptr);
    EXPECT_EQ(assetManager.refCount(GE::BUILT_IN_CUBE_ID), 2u);
}

TEST_F(AssetManagerMockDeviceTest, sceneLoadsPreRegisteredMeshAssetsByExplicitId)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto meshId = *GE::AssetID::from_string("00000000-0000-4000-8000-000000000077");
    context.registry.registerAsset(meshId, "mesh", GE::GltfMeshSource{
        .path = dummyMeshPath(), .index = 0, .primitiveMaterials = {GE::BUILT_IN_DEFAULT_MATERIAL_ID}
    });
    GE::Scene scene = makeSceneDescriptor("scene", {
        {sceneEntity1, {GE::MeshComponent{GE::AssetHandle<GE::Mesh>(meshId)}}}
    });
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets))
        completion.get();

    EXPECT_TRUE(assets.isLoaded(meshId));
    EXPECT_EQ(assets.refCount(meshId), 1u);
    EXPECT_EQ(scene.ecsRegistry().get<GE::MeshComponent>(sceneEntity1).mesh.id(), meshId);
}

TEST_F(AssetManagerMockDeviceTest, gameStartsFromIndependentRoot)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto source = makeSceneDescriptor("source", {
        {sceneEntity1, {GE::MeshComponent{GE::AssetHandle<GE::Mesh>()}}}
    });
    GE::Scene root("root");
    root.insert(source);
    root.insert(source);
    root.newEntity("root-only");
    {
        GE::Game game(GE::Game::Descriptor{
            .assetManager = &assets,
            .inputContext = {},
            .rootScene = root,
            .scriptLibrary = nullptr
        });
        EXPECT_EQ(game.rootScene().name(), "root");
        EXPECT_EQ(game.rootScene().ecsRegistry().entityCount(), 3u);
        EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_CUBE_ID));
        EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);

        game.rootScene().newEntity("game-only");
        EXPECT_EQ(game.rootScene().ecsRegistry().entityCount(), 4u);
        EXPECT_EQ(root.ecsRegistry().entityCount(), 3u);
    }
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, gameUpdatesRootScriptsWithTheSameDeltaTime)
{
    AssetTestContext context(m_device, m_threadPool);
    GE::ScriptLibrary scriptLibrary(GE_TEST_SCRIPT_LIB);
    std::weak_ptr<GE::Script> instance;
    {
        GE::Game game(GE::Game::Descriptor{
            .assetManager = &context.manager,
            .inputContext = {},
            .rootScene = makeSceneDescriptor("root", {
                {sceneEntity1, {GE::TransformComponent{}, GE::ScriptComponent{.name = "TestScript", .parameters = {{"speed", 7.0f}}}}},
                {sceneEntity2, {GE::TransformComponent{}, GE::ScriptComponent{.name = "TestScript"}}}
            }),
            .scriptLibrary = &scriptLibrary
        });
        instance = game.rootScene().ecsRegistry().get<GE::ScriptComponent>(sceneEntity1).instance;
        EXPECT_FALSE(instance.expired());

        constexpr float frameDelta = 0.016f;
        game.update(frameDelta);
        for (const auto id : {sceneEntity1, sceneEntity2})
            EXPECT_FLOAT_EQ(game.rootScene().ecsRegistry().get<GE::TransformComponent>(id).position.x, frameDelta);
    }
    EXPECT_TRUE(instance.expired());
}

TEST_F(AssetManagerMockDeviceTest, handleCopiesRetainAndMovesTransferOwnership)
{
    static_assert(std::is_nothrow_move_constructible_v<GE::AssetHandle<GE::Mesh>>);
    static_assert(std::is_nothrow_move_assignable_v<GE::AssetHandle<GE::Mesh>>);
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    GE::AssetHandle<GE::Mesh> handle(GE::BUILT_IN_CUBE_ID, assets);
    handle.completion().get();
    const auto material = GE::BUILT_IN_DEFAULT_MATERIAL_ID;
    EXPECT_EQ(assets.refCount(material), 1u);
    auto copy = handle;
    EXPECT_EQ(assets.refCount(handle.id()), 2u);
    EXPECT_EQ(assets.refCount(material), 1u);
    auto moved = std::move(copy);
    auto& self = moved;
    moved = self;
    moved = std::move(self);
    EXPECT_TRUE(moved.isValid());
    EXPECT_FALSE(copy.isValid());
    EXPECT_EQ(assets.refCount(handle.id()), 2u);
    copy = moved;
    EXPECT_EQ(assets.refCount(handle.id()), 3u);
    moved = std::move(copy);
    EXPECT_FALSE(copy.isValid());
    EXPECT_EQ(assets.refCount(handle.id()), 2u);
    handle = {};
    EXPECT_TRUE(assets.isLoaded(moved.id()));
    moved = {};
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
    EXPECT_EQ(assets.refCount(material), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_NORMAL_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, finalHandleWaitsForPendingLoadBeforeRelease)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    std::promise<void> resume;
    auto wait = resume.get_future();
    auto blocker = m_threadPool.submit([&] { wait.get(); });
    auto lease = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    auto released = std::async(std::launch::async, [lease = std::move(lease)]() mutable { lease = {}; });
    EXPECT_EQ(released.wait_for(std::chrono::milliseconds(0)), std::future_status::timeout);
    resume.set_value();
    blocker.get();
    released.get();
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_DEFAULT_MATERIAL_ID), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, concurrentAcquisitionsShareOneLoadPerAsset)
{
    GE::ThreadPool threads(2);
    AssetTestContext context(m_device, threads);
    auto& assets = context.manager;
    EXPECT_CALL(m_device, submitCommandBuffers(testing::An<const std::shared_ptr<gfx::CommandBuffer>&>()))
        .Times(4);

    std::promise<void> start;
    const auto ready = start.get_future().share();
    auto acquire = [&] {
        ready.wait();
        return GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    };
    auto firstTask = std::async(std::launch::async, acquire);
    auto secondTask = std::async(std::launch::async, acquire);
    start.set_value();

    auto first = firstTask.get();
    auto second = secondTask.get();
    first.completion().get();
    second.completion().get();
    EXPECT_EQ(&first.ressource(), &second.ressource());
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_DEFAULT_MATERIAL_ID), 1u);
}

TEST_F(AssetManagerMockDeviceTest, reacquiringPendingAssetSharesItsSubmission)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    EXPECT_CALL(m_device, submitCommandBuffers(testing::An<const std::shared_ptr<gfx::CommandBuffer>&>()))
        .Times(1);
    EXPECT_CALL(m_device, waitCommandBuffer(testing::_)).Times(0);

    std::promise<void> resume;
    auto gate = resume.get_future();
    auto blocker = m_threadPool.submit([&] { gate.get(); });
    auto texture = GE::AssetHandle<gfx::Texture>(GE::BUILT_IN_WHITE_TEXTURE_ID, assets);
    auto release = std::async(std::launch::async, [texture = std::move(texture)]() mutable { texture = {}; });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID) != 0 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    auto retained = GE::AssetHandle<gfx::Texture>(GE::BUILT_IN_WHITE_TEXTURE_ID, assets);
    EXPECT_FALSE(retained.isReady());

    resume.set_value();
    blocker.get();
    release.get();
    retained.completion().get();
    EXPECT_TRUE(assets.isLoaded(retained.id()));
    EXPECT_EQ(assets.refCount(retained.id()), 1u);
}

TEST_F(AssetManagerMockDeviceTest, frameGraphRetainsTextureSlot)
{
    AssetTestContext context(m_device, m_threadPool);
    auto texture = GE::AssetHandle<gfx::Texture>(GE::BUILT_IN_WHITE_TEXTURE_ID, context.manager);
    texture.completion().get();

    GE::FrameGraphBuilder builder;
    builder.setBackBuffer(builder.newTexture(testBackBufferDescriptor()));
    const auto slot = builder.textureIndex(texture);
    auto frame = std::move(builder).build();

    texture = {};
    EXPECT_EQ(context.manager.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 1u);
    EXPECT_EQ(frame.retainedTextures.front().bindlessHandle(), slot);

    frame.retainedTextures.clear();
    EXPECT_FALSE(context.manager.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, rendererDrainFreesOldTextureBeforeReacquiringReusedUuid)
{
    const auto id = *GE::AssetID::from_string("00000000-0000-4000-8000-000000000001");
    AssetTestContext context(m_device, m_threadPool);
    context.registry.registerAsset(id, "old texture", GE::FlatColorTextureSource{
        .color = {1.0f, 0.0f, 0.0f, 1.0f}, .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });

    TestSurface surface;
    GE::Renderer renderer(m_device, surface, context.textures);
    GE::AssetHandle<gfx::Texture> oldTexture(id, context.manager);
    oldTexture.completion().get();
    const auto slot = oldTexture.bindlessHandle();
    for (uint32_t i = 0; i < GE::maxFrameInFlight; ++i) {
        GE::FrameGraphBuilder builder;
        builder.setBackBuffer(builder.newTexture(testBackBufferDescriptor()));
        EXPECT_EQ(builder.textureIndex(oldTexture), slot);
        renderer.renderFrame(std::move(builder).build());
    }
    oldTexture = {};

    uint32_t remainingLeases = GE::maxFrameInFlight;
    {
        testing::InSequence sequence;
        EXPECT_CALL(m_device, waitCommandBuffer(testing::_)).Times(GE::maxFrameInFlight)
            .WillRepeatedly([&](const gfx::CommandBuffer&) {
                EXPECT_EQ(context.manager.refCount(id), remainingLeases);
                --remainingLeases;
            });
        EXPECT_CALL(*m_textureParameterBlock, clearBinding(1u, slot))
            .WillOnce([&](uint32_t, uint32_t) { EXPECT_EQ(remainingLeases, 0u); });
    }
    renderer.drain();
    renderer.drain();
    EXPECT_FALSE(context.manager.isLoaded(id));
    EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_textureParameterBlock.get()));

    GE::AssetRegistry nextRegistry;
    nextRegistry.registerAsset(id, "new texture", GE::FlatColorTextureSource{
        .color = {0.0f, 1.0f, 0.0f, 1.0f}, .pixelFormat = gfx::PixelFormat::RGBA8_sRGB
    });
    context.registry = std::move(nextRegistry);

    EXPECT_CALL(*m_commandBuffer, copyBufferToTexture(testing::_, 0u, testing::_, 0u))
        .WillOnce([](const std::shared_ptr<gfx::Buffer>& buffer, size_t, const std::shared_ptr<gfx::Texture>&, uint32_t) {
            EXPECT_EQ(buffer->content<std::byte>()[0], std::byte{0});
            EXPECT_EQ(buffer->content<std::byte>()[1], std::byte{255});
        });
    GE::AssetHandle<gfx::Texture> newTexture(id, context.manager);
    newTexture.completion().get();
    EXPECT_EQ(newTexture.bindlessHandle(), slot);
}

TEST_F(AssetManagerMockDeviceTest, failedDependencyPropagatesAndReleasesEntireChainOnOneWorker)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    EXPECT_CALL(m_device, newTexture(testing::_))
        .WillOnce(testing::Throw(std::runtime_error("texture creation failed")))
        .WillRepeatedly([](const gfx::Texture::Descriptor& desc) { return std::make_unique<TestTexture>(desc); });
    auto lease = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    const auto completion = lease.completion();
    EXPECT_THROW(completion.get(), std::runtime_error);
    lease = {};
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_DEFAULT_MATERIAL_ID), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_NORMAL_TEXTURE_ID), 0u);
    auto retry = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    EXPECT_NO_THROW(retry.completion().get());
}

TEST_F(AssetManagerMockDeviceTest, snapshotsStayPassiveWhileSceneCopiesRetainAssets)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    GE::Scene root("root");
    auto mesh = root.newEntity("mesh");
    mesh.emplace<GE::MeshComponent>();
    for (auto& completion : GE::loadEntityAssets(root.ecsRegistry(), assets))
        completion.get();
    std::vector<GE::Scene> stored;
    stored.push_back(root.snapshot());
    EXPECT_FALSE(stored.front().ecsRegistry().get<GE::MeshComponent>(mesh.entityId).mesh.isValid());
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    auto copy = root;
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    stored.clear();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    auto moved = std::move(copy);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    root.ecsRegistry().deleteEntityID(mesh.entityId);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    moved.ecsRegistry().get<GE::MeshComponent>(mesh.entityId).mesh = {};
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, insertingStoredSceneTwiceOwnsIndependentReferences)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    std::vector<GE::Scene> stored;
    stored.emplace_back("source");
    auto source = stored.front().newEntity("mesh");
    source.emplace<GE::MeshComponent>();
    GE::Scene root("root");
    const auto first = root.insert(stored.front());
    const auto second = root.insert(stored.front());
    for (auto& completion : GE::loadEntityAssets(root.ecsRegistry(), assets))
        completion.get();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    const auto firstId = first.at(source.entityId);
    const auto secondId = second.at(source.entityId);
    stored.clear();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
    root.ecsRegistry().deleteEntityID(firstId);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_TRUE(root.ecsRegistry().get<GE::MeshComponent>(secondId).mesh.isValid());
    root.ecsRegistry().deleteEntityID(secondId);
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_CUBE_ID));
}

TEST_F(AssetManagerMockDeviceTest, retainedMeshKeepsMaterialAndTexturesAliveAfterLeaseRelease)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    auto lease = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    lease.completion().get();
    auto mesh = assets.getRessource<GE::Mesh>(GE::BUILT_IN_CUBE_ID);
    lease = {};
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_CUBE_ID));
    EXPECT_TRUE(assets.isLoaded(mesh->subMeshes.front().material.id()));
    EXPECT_TRUE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    mesh.reset();
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    EXPECT_FALSE(assets.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, defaultMaterialsBelongToTheirOwnManager)
{
    AssetTestContext firstContext(m_device, m_threadPool);
    AssetTestContext secondContext(m_device, m_threadPool);
    auto& first = firstContext.manager;
    auto& second = secondContext.manager;
    auto firstLease = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, first);
    auto secondLease = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, second);
    firstLease.completion().get();
    secondLease.completion().get();
    EXPECT_NE(first.getRessource<GE::Material>(GE::BUILT_IN_DEFAULT_MATERIAL_ID), second.getRessource<GE::Material>(GE::BUILT_IN_DEFAULT_MATERIAL_ID));
    firstLease = {};
    EXPECT_FALSE(first.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
    EXPECT_TRUE(second.isLoaded(GE::BUILT_IN_WHITE_TEXTURE_ID));
}

TEST_F(AssetManagerMockDeviceTest, archetypeChangesTransferMeshLeasesWithoutChangingCounts)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    GE::Scene scene("scene");
    auto entity = scene.newEntity("mesh");
    entity.emplace<GE::MeshComponent>(GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets));
    entity.get<GE::MeshComponent>().mesh.completion().get();
    entity.emplace<GE::TransformComponent>();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::NameComponent>();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::TransformComponent>();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    entity.remove<GE::MeshComponent>();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, distinctMeshesShareOneMaterialAndItsTextureLeases)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto material = GE::BUILT_IN_DEFAULT_MATERIAL_ID;
    const auto otherMesh = context.registry.registerAsset("triangle", GE::GltfMeshSource{
        .path = dummyMeshPath(), .index = 0, .primitiveMaterials = {material}
    });
    auto first = GE::AssetHandle<GE::Mesh>(GE::BUILT_IN_CUBE_ID, assets);
    auto second = GE::AssetHandle<GE::Mesh>(otherMesh, assets);
    first.completion().get();
    second.completion().get();
    EXPECT_EQ(assets.getRessource<GE::Mesh>(GE::BUILT_IN_CUBE_ID)->subMeshes.front().material.id(), material);
    EXPECT_EQ(assets.getRessource<GE::Mesh>(otherMesh)->subMeshes.front().material.id(), material);
    EXPECT_EQ(assets.refCount(material), 2u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    first = {};
    EXPECT_EQ(assets.refCount(material), 1u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 3u);
    second = {};
    EXPECT_EQ(assets.refCount(material), 0u);
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_WHITE_TEXTURE_ID), 0u);
}

TEST_F(AssetManagerMockDeviceTest, entityAssetLoadingAcceptsAnOptionalSubsetAndDoesNotAcquireTwice)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    GE::Scene scene("scene");
    auto first = scene.newEntity("first");
    first.emplace<GE::MeshComponent>();
    auto second = scene.newEntity("second");
    second.emplace<GE::MeshComponent>();
    EXPECT_TRUE(GE::loadEntityAssets(scene.ecsRegistry(), assets, std::span<const GE::EntityID>{}).empty());
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 0u);
    const std::array ids{first.entityId};
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets, std::span<const GE::EntityID>(ids)))
        completion.get();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 1u);
    EXPECT_FALSE(second.get<GE::MeshComponent>().mesh.isValid());
    for (auto& completion : GE::loadEntityAssets(scene.ecsRegistry(), assets))
        completion.get();
    EXPECT_EQ(assets.refCount(GE::BUILT_IN_CUBE_ID), 2u);
}

TEST_F(AssetManagerMockDeviceTest, renderPassPropagatesTheMeshLoadFailure)
{
    AssetTestContext context(m_device, m_threadPool);
    auto& assets = context.manager;
    const auto path = missingPositionDummyMeshPath();
    context.importGltf(path);
    const auto id = assetNamed(context.registry, GE::AssetType::mesh, "triangle");
    GE::Scene scene("scene");
    auto entity = scene.newEntity("mesh");
    entity.emplace<GE::TransformComponent>();
    entity.emplace<GE::MeshComponent>(GE::AssetHandle<GE::Mesh>(id, assets));
    EXPECT_THROW(entity.get<GE::MeshComponent>().mesh.completion().get(), std::runtime_error);
    GE::FrameGraphBuilder builder;
    builder.newTexture("backBuffer", {64, 64}, gfx::PixelFormat::BGRA8_unorm);
    builder.newTexture("viewportEntityIds", {64, 64}, gfx::PixelFormat::RG32Uint);
    builder.newTexture("depthBuffer", {64, 64}, gfx::PixelFormat::Depth32Float);
    const GE::TexturedGeometryPass pass(scene, glm::mat4(1.0f), glm::vec3(0.0f));
    EXPECT_THROW(pass.record(builder), std::runtime_error);
}

} // namespace

} // namespace GE_tests
