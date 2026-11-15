/*
 * ---------------------------------------------------
 * AssetManager.cpp
 *
 * Author: Thomas Choquet <semoir.dense-0h@icloud.com>
 * Date: 2024/08/13 12:00:28
 * ---------------------------------------------------
 */

#include "Game-Engine/AssetManager.hpp"
#include "Game-Engine/AssetContainer.hpp"
#include "Game-Engine/AssetLocation.hpp"
#include "Game-Engine/ManagableAsset.hpp"
#include "Game-Engine/Mesh.hpp"
#include "Game-Engine/MeshAssetLoader.hpp"
#include "Graphics/Texture.hpp"
#include "TextureTable.hpp"
#include "fastgltf/types.hpp"

#include <glm/glm.hpp>
#include <tracy/Tracy.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <future>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace GE
{

namespace
{

bool isGltfPath(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".gltf" || extension == ".glb";
}

bool isImagePath(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga";
}

} // namespace

AssetManager::AssetManager(gfx::Device* device, ThreadPool* threadPool)
    : m_device(device)
    , m_threadPool(threadPool)
{
    assert(m_device != nullptr);
    assert(m_threadPool != nullptr);

    registerBuiltIns();
}

void AssetManager::registerBuiltIns()
{
    const glm::vec4 whiteColor(1.0f);
    [[maybe_unused]] const AssetID builtInWhiteTextureId = registerAsset<gfx::Texture>(
        BUILT_IN_WHITE_TEXTURE_ID,
        "built_in_white_texture",
        std::nullopt,
        std::array<AssetID, 0>(),
        AssetLoader<gfx::Texture>(m_device, this, whiteColor)
    );
    assert(builtInWhiteTextureId == BUILT_IN_WHITE_TEXTURE_ID);

    [[maybe_unused]] const AssetID builtInNormalTextureId = registerAsset<gfx::Texture>(
        BUILT_IN_NORMAL_TEXTURE_ID,
        "built_in_normal_texture",
        std::nullopt,
        std::array<AssetID, 0>(),
        AssetLoader<gfx::Texture>(m_device, this, glm::vec4(0.5f, 0.5f, 1.0f, 1.0f), gfx::PixelFormat::RGBA8_unorm)
    );
    assert(builtInNormalTextureId == BUILT_IN_NORMAL_TEXTURE_ID);

    [[maybe_unused]] const AssetID builtInCubeId = registerAsset<Mesh>(
        BUILT_IN_CUBE_ID,
        "build_in_cube",
        std::nullopt,
        std::array<AssetID, 0>{},
        AssetLoader<Mesh>(m_device, this, BuiltInMesh::cube)
    );
    assert(builtInCubeId == BUILT_IN_CUBE_ID);
}

AssetID AssetManager::defaultMaterial()
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    if (!m_defaultMaterial) {
        m_defaultMaterial = registerAsset<Material>(std::nullopt, "built_in_default_material", std::nullopt,
            std::array{BUILT_IN_WHITE_TEXTURE_ID, BUILT_IN_NORMAL_TEXTURE_ID},
            AssetLoader<Material>(m_device, this, BuiltInMaterial::defaultMaterial));
        setDependencies(BUILT_IN_CUBE_ID, {*m_defaultMaterial});
    }
    return *m_defaultMaterial;
}

void AssetManager::setDependencies(AssetID id, const std::vector<AssetID>& dependencies)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    std::visit([&](auto& record) {
        if (record.dependentAssets != dependencies) {
            assert(record.loadCount == 0);
            record.dependentAssets = dependencies;
        }
    }, m_assetHandles.at(id));
}

void AssetManager::reset()
{
    std::scoped_lock lock(m_registeredAssetsMutex);
#ifndef NDEBUG
    for (const auto& [id, record] : m_assetHandles) {
        (void)id;
        assert(std::visit([](const auto& value) { return value.loadCount == 0; }, record));
    }
#endif
    m_assetHandles.clear();
    m_registeredAssets.clear();
    m_defaultMaterial.reset();
    registerBuiltIns();
}

void AssetManager::refreshDependencies()
{
    const auto paths = assetContainerPaths();
    for (const auto& path : paths) {
        if (isGltfPath(path))
            importGltf(path);
    }
    defaultMaterial();
}

void AssetManager::importGltf(const std::filesystem::path& path)
{
    ZoneScopedN("AssetManager::importGltf");
    std::scoped_lock lock(m_registeredAssetsMutex);
    auto container = assetContainer(path);
    auto* gltf = dynamic_cast<GltfAssetContainer*>(container.get());
    assert(gltf);
    const auto& asset = gltf->asset();

    auto registerTexture = [&](const auto& info, AssetID fallback, gfx::PixelFormat format = gfx::PixelFormat::RGBA8_sRGB) {
        if (!info)
            return fallback;
        const auto& texture = asset.textures.at(info->textureIndex);
        assert(texture.imageIndex);
        const std::string name = !texture.name.empty() ? std::string(texture.name)
            : !asset.images[*texture.imageIndex].name.empty() ? std::string(asset.images[*texture.imageIndex].name)
            : std::format("{}#texture{}", path.stem().string(), info->textureIndex);
        return registerAsset(std::nullopt, name,
            VAssetLocation(AssetLocation<gfx::Texture>{path, info->textureIndex, format}), std::array<AssetID, 0>{});
    };

    for (std::size_t index = 0; const auto& material : asset.materials) {
        std::set<AssetID> textures{
            registerTexture(material.pbrData.baseColorTexture, BUILT_IN_WHITE_TEXTURE_ID),
            registerTexture(material.pbrData.metallicRoughnessTexture, BUILT_IN_WHITE_TEXTURE_ID, gfx::PixelFormat::RGBA8_unorm),
            registerTexture(material.normalTexture, BUILT_IN_NORMAL_TEXTURE_ID, gfx::PixelFormat::RGBA8_unorm),
            registerTexture(material.emissiveTexture, BUILT_IN_WHITE_TEXTURE_ID)
        };
        const std::string name = material.name.empty() ? std::format("{}#material{}", path.stem().string(), index) : std::string(material.name);
        const auto dependencies = textures | std::ranges::to<std::vector>();
        const AssetID id = registerAsset(std::nullopt, name,
            VAssetLocation(AssetLocation<Material>{path, index++}), dependencies);
        setDependencies(id, dependencies);
    }

    for (std::size_t index = 0; const auto& mesh : asset.meshes) {
        std::set<AssetID> materials;
        for (const auto& primitive : mesh.primitives) {
            materials.insert(primitive.materialIndex
                ? assetId(VAssetLocation(AssetLocation<Material>{path, *primitive.materialIndex}))
                : defaultMaterial());
        }
        const std::string name = mesh.name.empty() ? std::format("{}#mesh{}", path.stem().string(), index) : std::string(mesh.name);
        const auto dependencies = materials | std::ranges::to<std::vector>();
        const AssetID id = registerAsset(std::nullopt, name,
            VAssetLocation(AssetLocation<Mesh>{path, index++}), dependencies);
        setDependencies(id, dependencies);
    }
}

AssetLease AssetManager::load(AssetID id)
{
    return AssetLease(this, id, loadAsset(id));
}

void AssetManager::retain(AssetID id)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    std::visit([](auto& record) {
        assert(record.loadCount > 0);
        ++record.loadCount;
    }, m_assetHandles.at(id));
}

std::shared_future<void> AssetManager::loadAsset(AssetID assetId)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    return std::visit([&]<ManagableAsset T>(AssetRecord<T>& handle) -> std::shared_future<void> {
        loadAsset<T>(assetId);
        return handle.voidFuture;
    },
    m_assetHandles.at(assetId));
}

void AssetManager::unloadAsset(AssetID assetId)
{
    std::unique_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    std::visit([&](auto& record) {
        assert(record.future.valid());
        assert(record.loadCount > 0);
        if (record.loadCount > 1) {
            --record.loadCount;
            return;
        }

        // TODO: Release pending loads without blocking.
        auto pending = record.future;
        lock.unlock();
        pending.wait();
        lock.lock();
        if (--record.loadCount != 0)
            return;

        using T = typename std::decay_t<decltype(record)>::AssetType;
        if constexpr (std::same_as<T, gfx::Texture>) {
            if (record.loadStatus.load() == LoadStatus::loaded)
                removeTexture(assetId);
        }
        auto retired = std::move(record.future);
        record.voidFuture = {};
        record.loadStatus.store(LoadStatus::unloaded);
        lock.unlock();
        // Loaded objects may release child leases when their futures are destroyed.
    }, m_assetHandles.at(assetId));
}

AssetManager::~AssetManager()
{
    // Retire parents before children while every registration is still available.
    auto retire = [&]<typename T>() {
        for (auto& [id, value] : m_assetHandles) {
            auto* record = std::get_if<AssetRecord<T>>(&value);
            if (!record || !record->future.valid())
                continue;
            record->future.wait();
            if constexpr (std::same_as<T, gfx::Texture>) {
                if (record->loadStatus.load() == LoadStatus::loaded)
                    removeTexture(id);
            }
            record->future = {};
            record->voidFuture = {};
            record->loadCount = 0;
        }
    };
    retire.template operator()<Mesh>();
    retire.template operator()<Material>();
    retire.template operator()<gfx::Texture>();
}

std::set<std::filesystem::path> AssetManager::assetContainerPaths() const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    return m_registeredAssets
        | std::views::keys
        | std::views::transform([](const VAssetLocation& vLocation) -> const std::filesystem::path& {
            return std::visit([]<typename T>(const AssetLocation<T>& location) -> const std::filesystem::path& {
                return location.containerPath;
            }, vLocation);
        })
        | std::ranges::to<std::set>();
}

AssetID AssetManager::assetId(const VAssetLocation& location) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(m_registeredAssets.contains(location));
    return m_registeredAssets.at(location);
}

std::string_view AssetManager::assetName(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetRecord<T>& handle) -> std::string_view {
        return handle.name;
    }, vHandle);
}

std::vector<AssetID> AssetManager::assetDependencies(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetRecord<T>& handle) -> std::vector<AssetID> {
        return handle.dependentAssets;
    }, vHandle);
}

std::optional<VAssetLocation> AssetManager::assetLocation(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetRecord<T>& handle) -> std::optional<VAssetLocation> {
        return handle.location;
    }, vHandle);
}

uint32_t AssetManager::assetLoadCount(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetRecord<T>& handle) -> uint32_t {
        return handle.loadCount;
    }, vHandle);
}

void AssetManager::setTexture(AssetID assetId, const std::shared_ptr<gfx::Texture>& texture)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    assert(assetTypeIs<gfx::Texture>(assetId));
    assert(texture);

    if (std::shared_ptr<TextureTable> textureTable = m_textureTable.lock())
        textureTable->addTexture(assetId, texture);
}

void AssetManager::removeTexture(AssetID assetId)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    assert(assetTypeIs<gfx::Texture>(assetId));

    if (std::shared_ptr<TextureTable> textureTable = m_textureTable.lock())
        textureTable->removeTexture(assetId);
}

void AssetManager::attachTextureTable(const std::shared_ptr<TextureTable>& textureTable)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(textureTable);

    m_textureTable = textureTable;

    for (const auto& [assetId, vHandle] : m_assetHandles) {
        std::visit([&]<ManagableAsset T>(const AssetRecord<T>& handle) {
            if constexpr (std::same_as<T, gfx::Texture>) {
                if (handle.loadCount == 0 || handle.future.valid() == false)
                    return;
                if (handle.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                    return;
                textureTable->addTexture(assetId, handle.future.get());
            }
        }, vHandle);
    }
}

bool AssetManager::isRegistered(const VAssetLocation& location) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    return m_registeredAssets.contains(location);
}

bool AssetManager::isValidAssetId(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    return m_assetHandles.contains(assetId);
}

bool AssetManager::isAssetLoaded(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    ZoneScoped;
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetRecord<T>& handle) -> bool {
        return handle.loadStatus.load() == LoadStatus::loaded;
    }, vHandle);
}

bool AssetManager::isAssetContainerLoaded(const std::filesystem::path& path) const
{
    std::lock_guard lock(m_assetContainersMutex);

    const auto it = m_assetContainers.find(path);
    return it != m_assetContainers.end() && it->second.expired() == false;
}

std::shared_ptr<AssetContainer> AssetManager::assetContainer(const std::filesystem::path& path)
{
    std::lock_guard lock(m_assetContainersMutex);

    if (auto it = m_assetContainers.find(path); it != m_assetContainers.end()) {
        if (std::shared_ptr<AssetContainer> container = it->second.lock())
            return container;
    }

    std::shared_ptr<AssetContainer> container;
    if (isImagePath(path))
        container = std::make_shared<ImageAssetContainer>(path);
    else if (isGltfPath(path))
        container = std::make_shared<GltfAssetContainer>(path);
    else
        throw std::runtime_error("unsupported asset container: " + path.string());

    m_assetContainers[path] = container;
    return container;
}

} // namespace GE
