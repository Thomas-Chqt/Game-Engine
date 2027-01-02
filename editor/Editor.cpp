/*
 * ---------------------------------------------------
 * Editor.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/09/03 14:42:56
 * ---------------------------------------------------
 */

#include "Editor.hpp"
#include "EditorTheme.hpp"
#include "EditorUiState.hpp"
#include "Game-Engine/AssetHandle.hpp"
#include "Project.hpp"
#include "yaml_convert/convert_project.hpp"
#include "ImGuiRenderPass.hpp"

#include <Game-Engine/BuiltInPasses.hpp>
#include <Game-Engine/Event.hpp>
#include <Game-Engine/RawInput.hpp>
#include <Game-Engine/AssetManager.hpp>
#include <Game-Engine/ECSView.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/FrameGraph.hpp>
#include <Game-Engine/Components.hpp>
#include <Game-Engine/Script.hpp>
#include <Game-Engine/Scene.hpp>
#include <Game-Engine/InputFwd.hpp>
#include <Game-Engine/InputContext.hpp>
#include <Game-Engine/ECSRegistry.hpp>
#include <Game-Engine/Input.hpp>
#include <Game-Engine/AssetID.hpp>
#include <Game-Engine/EntityID.hpp>
#include <Game-Engine/GltfImporter.hpp>
#include <Game-Engine/Mesh.hpp>

#include <Graphics/Enums.hpp>
#include <Graphics/Buffer.hpp>

#include <yaml-cpp/yaml.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>

#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <imgui.h>
#include <gfx_imgui/gfx_imgui.hpp>

#include <array>
#include <format>
#include <fstream>
#include <memory>
#include <functional>
#include <print>
#include <stdexcept>
#include <string>
#include <utility>
#include <cassert>
#include <cstddef>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <expected>
#include <imgui.h>
#include <ranges>
#include <filesystem>
#include <memory>
#include <utility>
#include <cassert>
#include <span>
#include <vector>
#include <chrono>
#include <optional>
#include <cstddef>
#include <bit>
#include <unordered_set>

namespace GE_Editor
{

namespace
{

std::expected<Project, std::string> loadProjectFile(const std::filesystem::path& path)
{
    ZoneScoped;

    Project project;

    std::ifstream file(path);
    if (file.is_open() == false)
        return std::unexpected(std::format("unable to open file : {}", path.string()));

    try {
        const YAML::Node projectNode = YAML::Load(file);
        if (!YAML::convert<Project>::decode(projectNode, project))
            return std::unexpected(std::format("unable to load project file : {}", path.string()));
    }
    catch (const YAML::Exception& error) {
        return std::unexpected(std::format("unable to load project file {}: {}", path.string(), error.what()));
    }

    return project;
}

}

Editor::Editor(std::span<const char*> args)
    : m_uiState(std::make_unique<EditorUiState>())
{
    ImGui::CreateContext();
    Theme::apply();
    Theme::loadFont();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;
    io.BackendPlatformUserData = &window();
    io.BackendPlatformName = "Game-Engine Editor";
    io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_HasSetMousePos;

    ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
    platformIO.Platform_GetClipboardTextFn = [](ImGuiContext*) {
        auto& window = *static_cast<GE::Window*>(ImGui::GetIO().BackendPlatformUserData);
        return window.clipboardString().data();
    };
    platformIO.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
        auto& window = *static_cast<GE::Window*>(ImGui::GetIO().BackendPlatformUserData);
        window.setClipboardString(text);
    };

    gfx::imgui::init(device(), gfx::imgui::InitInfo{
        .colorAttachmentPixelFormats = {gfx::PixelFormat::BGRA8_sRGB}
    });
    m_imguiGuard = {
        std::bit_cast<void*>(1zu),
        [&device=device()](void*){
            ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
            platformIO.Platform_GetClipboardTextFn = nullptr;
            platformIO.Platform_SetClipboardTextFn = nullptr;
            ImGuiIO& io = ImGui::GetIO();
            io.BackendFlags &= ~(ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_HasSetMousePos);
            io.BackendPlatformName = nullptr;
            io.BackendPlatformUserData = nullptr;
            gfx::imgui::shutdown(device);
            ImGui::DestroyContext();
        }
    };

    loadProject(makeDefaultProject());

    if (args.size() == 2) {
        std::filesystem::path path = args[1];
        auto project = loadProjectFile(path);
        if (project.has_value()) {
            m_projectFilePath = path;
            loadProject(std::move(project.value()));
        }
        else {
            std::println(stderr, "{}", project.error());
        }
    }

    GE::Range2DInput editorCameraMoveInput;
    editorCameraMoveInput.setMapper<GE::KeyboardButton>(GE::InputMapper<GE::KeyboardButton, GE::Range2DInput>::Descriptor{
        .xPos = GE::KeyboardButton::d, .xNeg = GE::KeyboardButton::a, .yPos = GE::KeyboardButton::w, .yNeg = GE::KeyboardButton::s,
    });
    m_editorInputContext.addInput("camera_move", editorCameraMoveInput);

    GE::Range2DInput editorCameraRotationInput;
    editorCameraRotationInput.setMapper<GE::KeyboardButton>(GE::InputMapper<GE::KeyboardButton, GE::Range2DInput>::Descriptor{
        .xPos = GE::KeyboardButton::up, .xNeg = GE::KeyboardButton::down, .yPos = GE::KeyboardButton::right, .yNeg = GE::KeyboardButton::left,
    });
    m_editorInputContext.addInput("camera_rotate", editorCameraRotationInput);

    m_editorInputContext.setInputCallback<GE::Range2DInput>("camera_move", [this](const glm::vec2& value) {
        const bool macShortcuts = ImGui::GetIO().ConfigMacOSXBehaviors;
        const auto leftModifier = static_cast<GE::KeyboardButton>(macShortcuts ? GLFW_KEY_LEFT_SUPER : GLFW_KEY_LEFT_CONTROL);
        const auto rightModifier = static_cast<GE::KeyboardButton>(macShortcuts ? GLFW_KEY_RIGHT_SUPER : GLFW_KEY_RIGHT_CONTROL);
        const bool shortcutModifierDown = window().isPressed(leftModifier) || window().isPressed(rightModifier);
        // Read the native keys before ImGui processes the frame so Select All cannot strafe the camera.
        m_editorCamera.onMoveInput({shortcutModifierDown ? std::max(value.x, 0.0f) : value.x, value.y});
    });
    m_editorInputContext.setInputCallback<GE::Range2DInput>("camera_rotate", [this](const glm::vec2& value) { m_editorCamera.onRotationInput(value); });

    pushInputContext(&m_editorInputContext);
    pushInputContext(&m_imguiInputContext);
}

void Editor::onUpdate(float deltaTime)
{
    ZoneScopedN("Editor::onUpdate");
    m_editorCamera.onUpdate(deltaTime);
    processDropedFiles();

    if (m_game.has_value())
    {
        ZoneScopedN("Editor::game update");
        m_game->update(deltaTime);
    }

    if (m_viewportReadbackFuture.valid() && m_viewportReadbackFuture.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto value = m_viewportReadbackFuture.get();
        auto& registry = m_editorRootScene.ecsRegistry();
        if (value && registry.isValidEntityID(*value))
            selectEntity(m_selectedEntities, *value, m_viewportReadbackToggleSelection);
        else if (!m_viewportReadbackToggleSelection)
            m_selectedEntities.clear();
    }

    renderImgui(deltaTime);
}

void Editor::onEvent(GE::Event& event)
{
    if (event.dispatch<GE::WindowRequestCloseEvent>([&](auto&) { terminate(); })) return;
}

void Editor::loadProject(Project&& project)
{
    ZoneScoped;

    m_uiState->sceneToRename.reset();
    if (m_game.has_value())
        stopGame();
    m_editorRootScene = GE::Scene{};
    m_scenes.clear();
    drainRenderer();
    assert(std::ranges::none_of(assetRegistry().records(), [this](const auto& record) {
        return assetManager().refCount(record.first) != 0;
    }));

    m_projectName = std::move(project.name);

    m_scriptLibPath = std::move(project.scriptLibPath);

    assetRegistry() = std::move(project.assets);
    m_gameInputs = project.inputs;

    m_scenes = std::move(project.scenes);
    for(auto& scene : m_scenes)
    {
        for (GE::Entity rootEntity : scene.ecsRegistry() | GE::ECSView<GE::NameComponent>() | GE::MakeEntity{} | std::views::filter([](GE::Entity entity){ return entity.hasParent() == false; }))
            rootEntity.updateTransformHierarchy();
    }
    for (GE::Entity rootEntity : project.rootScene.ecsRegistry() | GE::ECSView<GE::NameComponent>() | GE::MakeEntity{} | std::views::filter([](GE::Entity entity){ return entity.hasParent() == false; }))
        rootEntity.updateTransformHierarchy();

    m_editorCamera = project.editorCamera;
    setRootScene(std::move(project.rootScene));
    auto& registry = m_editorRootScene.ecsRegistry();
    std::erase_if(project.selectedEntityIds, [&](GE::EntityID id) { return !registry.isValidEntityID(id); });
    m_selectedEntities = std::move(project.selectedEntityIds);


    ImGui::LoadIniSettingsFromMemory(project.imguiSettings.c_str());

    if (m_scriptLibPath.has_value() && std::filesystem::exists(*m_scriptLibPath))
        reloadScriptLib();
    else
        m_scriptLibrary.reset();
}

void Editor::saveProject()
{
    assert(m_projectFilePath.has_value() && m_projectFilePath->empty() == false);
    const auto& projectPath = *m_projectFilePath;

    Project project{
        .name = m_projectName,

        .scriptLibPath = m_scriptLibPath,

        .inputs = m_gameInputs,

        .scenes = m_scenes,
        .rootScene = m_editorRootScene.snapshot(),

        .editorCamera = m_editorCamera,
        .selectedEntityIds = m_selectedEntities,

        .imguiSettings = ImGui::SaveIniSettingsToMemory(),
    };


    YAML::Emitter out;
    out << YAML::convert<Project>::encode(project, assetRegistry());
    if (!out.good())
        throw std::runtime_error("failed to serialize project");

    if (projectPath.has_parent_path())
        std::filesystem::create_directories(projectPath.parent_path());

    std::ofstream file(projectPath);
    if (!file.is_open())
        throw std::runtime_error("failed to open project file for writing");

    file << out.c_str();
    file.flush();
    if (!file.good())
        throw std::runtime_error("failed to write project file");
}

void Editor::setRootScene(GE::Scene scene)
{
    m_uiState->componentInspector = {};
    m_uiState->sceneGraph = {};
    m_uiState->selectionGizmo.cancel();
    m_viewportReadbackFuture = {};
    m_viewportReadbackRequest.reset();
    m_selectedEntities.clear();
    m_editorRootScene = std::move(scene);
    GE::loadEntityAssets(m_editorRootScene.ecsRegistry(), assetManager());
}

void Editor::insertScene(const GE::Scene& source)
{
    auto insertedIds = m_editorRootScene.insert(source) | std::views::values | std::ranges::to<std::unordered_set>();
    auto instertedMeshComps = m_editorRootScene.ecsRegistry()
        | GE::ECSView<GE::EntityID, GE::MeshComponent>()
        | std::views::filter([&](const auto& e){ return insertedIds.contains(e.template get<0>());})
        | std::views::transform([](const auto& e) -> GE::MeshComponent& { return e.template get<1>(); });
    std::ranges::for_each(instertedMeshComps, [&](GE::MeshComponent& meshComponent){
        assert(!meshComponent.mesh.isValid());
        meshComponent.mesh = GE::AssetHandle<GE::Mesh>(meshComponent.mesh.id(), assetManager());
    });

    m_viewportReadbackFuture = {};
    m_viewportReadbackRequest.reset();
    m_selectedEntities = std::move(insertedIds);
}

void Editor::selectAllEntities()
{
    m_viewportReadbackFuture = {};
    m_viewportReadbackRequest.reset();
    auto& registry = m_editorRootScene.ecsRegistry();
    m_selectedEntities.clear();
    m_selectedEntities.reserve(registry.entityCount());
    for (auto id : registry)
        m_selectedEntities.insert(id);
}

void Editor::reloadScriptLib()
{
    assert(m_scriptLibPath);
    assert(std::filesystem::exists(*m_scriptLibPath));
    assert(m_game.has_value() == false);
    assert(std::ranges::all_of(
        m_editorRootScene.ecsRegistry() | GE::ECSView<GE::ScriptComponent>(),
        [](const auto& e) -> bool { return e.template get<0>().instance == nullptr; }
    ));
    m_scriptLibrary.emplace(*m_scriptLibPath);
}

void Editor::startGame()
{
    assert(m_game.has_value() == false);
    assert(m_editorRootScene.activeCamera());
    m_game.emplace(GE::Game::Descriptor{
        .assetManager = &assetManager(),
        .inputContext = GE::InputContext(m_gameInputs),
        .rootScene = m_editorRootScene.snapshot(),
        .scriptLibrary = m_scriptLibrary ? &m_scriptLibrary.value() : nullptr,
    });
    setPrimaryInputContext(m_game->inputContext());
}

void Editor::stopGame()
{
    assert(m_game.has_value());
    setPrimaryInputContext(m_editorInputContext);
    m_game.reset();
}

Editor::~Editor() = default;

void Editor::setPrimaryInputContext(GE::InputContext& inputContext)
{
    popInputContext();
    popInputContext();

    pushInputContext(&inputContext);
    pushInputContext(&m_imguiInputContext);
}

void Editor::processDropedFiles()
{
    ZoneScopedN("Editor::processDropedFiles");

    while (const std::optional<std::filesystem::path> droppedFile = window().popDroppedFile())
    {
        if (std::filesystem::is_regular_file(*droppedFile) == false)
            continue;
        if (droppedFile->extension() == ".geproj") {
            auto project = loadProjectFile(*droppedFile);
            if (project.has_value()) {
                loadProject(std::move(project.value()));
                m_projectFilePath = *droppedFile;
            }
            else {
                std::println(stderr, "{}", project.error());
            }
            continue;
        }
        if (droppedFile->extension() == ".gltf" || droppedFile->extension() == ".glb") {
            try {
                GE::GltfImporter importer(assetContainers(), droppedFile.value());
                // TODO : let user inspect the file and choose what need to be imported
                auto [registry, scene] = std::move(importer).extract();
                scene.setName(droppedFile->stem().string());
                assetRegistry().insert(std::move(registry));
                m_scenes.push_back(std::move(scene));
            }
            catch (const std::runtime_error& error) {
                std::println(stderr, "{}", error.what());
            }
        }

    }
}

void Editor::recordFrameGraph(GE::FrameGraphBuilder& builder)
{
    ZoneScopedN("Editor::recordFrameGraph");

    const GE::Scene& scene = m_game ? m_game->rootScene() : m_editorRootScene;

    auto viewportBackBuffer = builder.newTexture("viewportBackBuffer", m_viewportSize, gfx::PixelFormat::BGRA8_sRGB);
    builder.aliasTexture("backBuffer", viewportBackBuffer);

    auto viewportEntityIds = builder.newTexture("viewportEntityIds", m_viewportSize, gfx::PixelFormat::RG32Uint);

    builder.newTexture("depthBuffer", m_viewportSize, gfx::PixelFormat::Depth32Float);

    auto windowBackBuffer = builder.newTexture("windowBackBuffer", window().frameBufferSize(), gfx::PixelFormat::BGRA8_sRGB);
    builder.setBackBuffer(windowBackBuffer);

    assert(m_viewportSize.second != 0);
    const float aspectRatio = static_cast<float>(m_viewportSize.first) / static_cast<float>(m_viewportSize.second);

    glm::mat4 viewProjectionMatrix;
    glm::vec3 cameraPosition;
    if (m_game.has_value())
    {
        const auto camera = scene.activeCamera();
        assert(camera.has_value());
        GE::const_Entity activeCamera = *camera;
        assert(activeCamera.registry != nullptr);
        assert(activeCamera.registry->isValidEntityID(activeCamera.entityId));
        assert(activeCamera.has<GE::TransformComponent>());
        assert(activeCamera.has<GE::CameraComponent>());

        glm::vec3 position;
        glm::quat rotation;

        [[maybe_unused]] glm::vec3 scale;
        [[maybe_unused]] glm::vec3 skew;
        [[maybe_unused]] glm::vec4 perspective;

        glm::decompose(activeCamera.worldTransform(), scale, rotation, position, skew, perspective);

        const glm::vec3 direction = rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 up = rotation * glm::vec3(0.0f, 1.0f, 0.0f);

        viewProjectionMatrix = activeCamera.get<GE::CameraComponent>().projectionMatrix(aspectRatio) * glm::lookAt(position, position + direction, up);
        cameraPosition = position;
    }
    else
    {
        viewProjectionMatrix = m_editorCamera.viewProjectionMatrix(aspectRatio);
        cameraPosition = m_editorCamera.position();
    }

    std::vector<GE::EntityID> pickingEntities;
    GE::TexturedGeometryPass{scene, viewProjectionMatrix, cameraPosition, &pickingEntities}
        .record(builder);

    ImGuiRenderPass{}
        .record(builder);

    if (m_viewportReadbackFuture.valid() == false && m_viewportReadbackRequest) {
        auto readBackBuffer = builder.newBuffer(gfx::Buffer::Descriptor{
            .size = static_cast<size_t>(m_viewportSize.first) * m_viewportSize.second * gfx::pixelFormatSize(gfx::PixelFormat::RG32Uint),
            .storageMode = gfx::ResourceStorageMode::hostVisible
        });

        builder.addPass(GE::FramePass{
            .kind = GE::FramePass::Kind::blit,
            .copyDestinationBuffers = {readBackBuffer},
            .copySourceTextures = {viewportEntityIds},
            .execute = [viewportEntityIds, readBackBuffer](GE::FramePass::ExecuteContext& ctx) {
                ctx.commandBuffer.copyTextureToBuffer(ctx.texture(viewportEntityIds), ctx.buffer(readBackBuffer));
            }
        });

        m_viewportReadbackToggleSelection = m_viewportReadbackRequest->toggleSelection;
        m_viewportReadbackFuture = builder.readback(readBackBuffer, [
            mousePos=m_viewportReadbackRequest->mousePosition,
            viewportSize=m_viewportSize,
            pickingEntities = std::move(pickingEntities)
        ](std::span<std::byte> bytes) -> std::optional<GE::EntityID> {
            const auto [width, height] = viewportSize;
            const auto [x, y] = mousePos;
            if (x >= width || y >= height)
                return std::nullopt;

            constexpr size_t pixelSize = 2 * sizeof(uint32_t);
            const uint64_t pixelIndex = uint64_t{y} * width + x;
            if (pixelIndex >= bytes.size() / pixelSize)
                return std::nullopt;

            std::array<uint32_t, 2> words{};
            const auto offset = static_cast<size_t>(pixelIndex) * pixelSize;
            std::memcpy(words.data(), bytes.data() + offset, pixelSize);
            const uint64_t token = uint64_t{words[0]} | (uint64_t{words[1]} << 32);
            // Zero is background. Other tokens index the frame's entity table starting at one.
            if (token == 0 || token > pickingEntities.size())
                return std::nullopt;
            return pickingEntities[static_cast<size_t>(token - 1)];
        });

        m_viewportReadbackRequest.reset();
    }
}

} // namespace GE_Editor
