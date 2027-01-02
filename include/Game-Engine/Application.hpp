/*
 * ---------------------------------------------------
 * Application.hpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/09/02 16:56:11
 * ---------------------------------------------------
 */

#ifndef APPLICATION_HPP
#define APPLICATION_HPP

#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/AssetRegistry.hpp"
#include "Game-Engine/Event.hpp"
#include "Game-Engine/Export.hpp"
#include "Game-Engine/FrameGraph.hpp"
#include "Game-Engine/InputContext.hpp"
#include "Game-Engine/Window.hpp"
#include "Game-Engine/Renderer.hpp"
#include "Game-Engine/ThreadPool.hpp"

#include <Graphics/Instance.hpp>
#include <Graphics/Device.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace GE
{

class AssetContainerCache;
class TextureTable;

class GE_API Application
{
public:
    Application();
    Application(const Application&) = delete;
    Application(Application&&) = delete;

    inline ThreadPool& threadPool() { return *m_threadPool; }
    inline Window& window() { return *m_window; }
    inline gfx::Device& device() { return *m_device; }
    inline AssetContainerCache& assetContainers() { return *m_assetContainers; }
    inline AssetRegistry& assetRegistry() { return *m_assetRegistry; }
    inline AssetManager& assetManager() { return *m_assetManager; }

    void run();
    void terminate();

    void pushInputContext(InputContext*);
    void popInputContext();

    virtual void onUpdate(float deltaTime) = 0;
    virtual void onEvent(Event&) = 0;

    virtual void recordFrameGraph(FrameGraphBuilder&) = 0;

    virtual ~Application();

protected:
    void drainRenderer();

private:
    std::unique_ptr<ThreadPool> m_threadPool;

    std::unique_ptr<void, std::function<void(void*)>> m_glfwGuard;
    std::unique_ptr<gfx::Instance> m_instance;
    std::unique_ptr<Window> m_window;

    std::unique_ptr<gfx::Device> m_device;
    std::unique_ptr<TextureTable> m_textureTable;

    std::unique_ptr<AssetContainerCache> m_assetContainers;
    std::unique_ptr<AssetRegistry> m_assetRegistry;
    std::unique_ptr<AssetManager> m_assetManager;

    std::unique_ptr<Renderer> m_renderer;

    std::vector<InputContext*> m_inputContextStack;

    bool m_running = false;

public:
    Application& operator = (const Application&) = delete;
    Application& operator = (Application&&) = delete;
};

}

#endif // APPLICATION_HPP
