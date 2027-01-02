/*
 * ---------------------------------------------------
 * Application.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/09/02 17:15:13
 * ---------------------------------------------------
 */

#include "Game-Engine/Application.hpp"
#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/Event.hpp"
#include "Game-Engine/ThreadPool.hpp"
#include "Game-Engine/Window.hpp"
#include "Game-Engine/Renderer.hpp"

#include "AssetContainerCache.hpp" // IWYU pragma: keep
#include "TextureTable.hpp"

#include <Graphics/Instance.hpp>
#include <Graphics/Surface.hpp>
#include <Graphics/Device.hpp>

#include <GLFW/glfw3.h>
#include <gfx_glfw/gfx_glfw.hpp>

#include <stdexcept>
#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <ranges>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

namespace GE
{

Application::Application()
{
    m_threadPool = std::make_unique<ThreadPool>(std::max<std::size_t>(1, std::thread::hardware_concurrency()));

    if (::glfwInit() != GLFW_TRUE)
        throw std::runtime_error("gltf init failed");
    m_glfwGuard = { std::bit_cast<void*>(1zu), [](void*){ ::glfwTerminate(); } };

    m_window = std::make_unique<Window>(Window::Descriptor{
        .width = 1280,
        .height = 720,
        .title = ""
    });

    m_instance = gfx::Instance::newInstance(gfx::Instance::Descriptor{
        .instanceExtension = gfx::glfw::getInstanceExtension()
    });
    if (m_instance == nullptr)
        throw std::runtime_error("instance creation failed");

    m_window->addEventCallBack(this, [&](Event& event)
    {
        event.dispatch<InputEvent>([this](InputEvent& inputEvent)
        {
            for (auto & it : std::ranges::reverse_view(m_inputContextStack))
                it->onInputEvent(inputEvent);
        });
        if (event.processed() == false)
            onEvent(event);
    });
    m_window->createSurface(m_instance.get());

    m_device = m_instance->newDevice(gfx::Device::Descriptor{
        .queueCaps = {
            .graphics = true,
            .compute = true,
            .transfer = true,
            .present = { m_window->surface() }
        }
    });
    if (m_device == nullptr)
        throw std::runtime_error("device creation failed");

    if (std::ranges::contains(m_window->surface()->supportedSurfaceFormat(*m_device), gfx::PixelFormat::BGRA8_sRGB, &gfx::SurfaceFormat::pixelFormat) == false)
        throw std::runtime_error("surface does not support the BGRA8_sRGB pixel format");

    if (m_window->surface()->supportedPresentModes(*m_device).contains(gfx::PresentMode::fifo) == false)
        throw std::runtime_error("surface does not support the fifo present mode");

    m_assetContainers = std::make_unique<AssetContainerCache>();
    m_assetRegistry = std::make_unique<AssetRegistry>();
    m_textureTable = std::make_unique<TextureTable>(*m_device);
    m_assetManager = std::make_unique<AssetManager>(*m_threadPool, *m_device, *m_assetContainers, *m_assetRegistry, *m_textureTable);
    m_renderer = std::make_unique<Renderer>(*m_device, *m_window->surface(), *m_textureTable);
}

void Application::run()
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point previousFrameTime;
    m_running = true;
    while (true)
    {
        const auto frameTime = Clock::now();
        const float deltaTime = previousFrameTime == Clock::time_point{}
            ? 1.0f / 60.0f
            : std::chrono::duration<float>(frameTime - previousFrameTime).count();
        previousFrameTime = frameTime;

        TracyCZoneN(glfwPollEventsCtx, "Application::poll events", true);
        ::glfwPollEvents();
        TracyCZoneEnd(glfwPollEventsCtx);

        TracyCZoneN(applicationDispachInputsCtx, "Application::dispatch input", true);
        for (InputContext* inputContext : m_inputContextStack)
            inputContext->dispatchInputs();
        TracyCZoneEnd(applicationDispachInputsCtx);

        if (m_running == false)
            break;

        onUpdate(deltaTime);

        FrameGraphBuilder frameGraphBuilder;
        recordFrameGraph(frameGraphBuilder);
        FrameGraph frameGraph = std::move(frameGraphBuilder).build();
        m_renderer->renderFrame(std::move(frameGraph));

        FrameMark;
    }
}

void Application::terminate()
{
    m_running = false;
}

void Application::pushInputContext(InputContext* inputContext)
{
    assert(inputContext != nullptr);
    m_inputContextStack.push_back(inputContext);
}

void Application::popInputContext()
{
    assert(m_inputContextStack.size() > 0);
    m_inputContextStack.pop_back();
}

Application::~Application() = default;

void Application::drainRenderer()
{
    m_renderer->drain();
}

}
