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

    [[maybe_unused]] const AssetID builtInDefaultMaterialId = registerAsset<Material>(
        BUILT_IN_DEFAULT_MATERIAL_ID,
        "built_in_default_material",
        std::nullopt,
        std::array{BUILT_IN_WHITE_TEXTURE_ID, BUILT_IN_NORMAL_TEXTURE_ID},
        AssetLoader<Material>(m_device, this, BuiltInMaterial::defaultMaterial)
    );
    assert(builtInDefaultMaterialId == BUILT_IN_DEFAULT_MATERIAL_ID);

    [[maybe_unused]] const AssetID builtInCubeId = registerAsset<Mesh>(
        BUILT_IN_CUBE_ID,
        "build_in_cube",
        std::nullopt,
        std::array{BUILT_IN_DEFAULT_MATERIAL_ID},
        AssetLoader<Mesh>(m_device, this, BuiltInMesh::cube)
    );
    assert(builtInCubeId == BUILT_IN_CUBE_ID);
}

void AssetManager::importGltf(const std::filesystem::path& path)
{
    ZoneScopedN("AssetManager::importGltf");
    std::scoped_lock lock(m_registeredAssetsMutex);

    std::shared_ptr<AssetContainer> container = assetContainer(path);
    auto* gltfContainer = dynamic_cast<GltfAssetContainer*>(container.get());
    assert(gltfContainer);

    const fastgltf::Asset& asset = gltfContainer->asset();
    for (std::size_t materialIndex = 0; const fastgltf::Material& material : asset.materials)
    {
        const std::string name = material.name.empty() == false
            ? std::string(material.name)
            : std::format("{}#material{}", path.stem().string(), materialIndex);

        std::set<AssetID> dependentAssets;
        auto registerDependentTexture = [&](const fastgltf::TextureInfo& textureInfo, gfx::PixelFormat pixelFormat = gfx::PixelFormat::RGBA8_sRGB) {
            fastgltf::Texture texure = asset.textures.at(textureInfo.textureIndex);
            assert(texure.imageIndex.has_value());
            std::string name = texure.name.empty() == false
                ? std::string(texure.name)
                : asset.images[*texure.imageIndex].name.empty() == false
                ? std::string(asset.images[*texure.imageIndex].name)
                : std::string(std::format("{}#texture{}", path.stem().string(), textureInfo.textureIndex));
            dependentAssets.insert(registerAsset(std::nullopt, name, VAssetLocation(AssetLocation<gfx::Texture>{path, textureInfo.textureIndex, pixelFormat}), std::array<AssetID, 0>{}));
        };

        if(material.pbrData.baseColorTexture.has_value())
            registerDependentTexture(material.pbrData.baseColorTexture.value());
        else
            dependentAssets.insert(BUILT_IN_WHITE_TEXTURE_ID);

        if (material.pbrData.metallicRoughnessTexture.has_value())
            registerDependentTexture(*material.pbrData.metallicRoughnessTexture, gfx::PixelFormat::RGBA8_unorm);
        else
            dependentAssets.insert(BUILT_IN_WHITE_TEXTURE_ID);

        if (material.normalTexture.has_value())
            registerDependentTexture(*material.normalTexture, gfx::PixelFormat::RGBA8_unorm);
        else
            dependentAssets.insert(BUILT_IN_NORMAL_TEXTURE_ID);

        if(material.emissiveTexture.has_value())
            registerDependentTexture(material.emissiveTexture.value());
        else
            dependentAssets.insert(BUILT_IN_WHITE_TEXTURE_ID);

        registerAsset(
            std::nullopt,
            name,
            VAssetLocation(AssetLocation<Material>{
                .containerPath = path,
                .index = materialIndex
            }),
            dependentAssets | std::ranges::to<std::vector>()
        );

        materialIndex++;
    }

    for (std::size_t meshIndex = 0; const fastgltf::Mesh& mesh : asset.meshes)
    {
        const std::string name = mesh.name.empty() == false
            ? std::string(mesh.name)
            : std::format("{}#mesh{}", path.stem().string(), meshIndex);

        std::set<AssetID> dependentAssets;
        for (const fastgltf::Primitive& primitive : mesh.primitives)
        {
            if (primitive.materialIndex.has_value() == false)
                dependentAssets.insert(BUILT_IN_DEFAULT_MATERIAL_ID);
            else
                dependentAssets.insert(assetId(VAssetLocation(AssetLocation<Material>{path, *primitive.materialIndex})));
        }

        registerAsset(
            std::nullopt,
            name,
            VAssetLocation(AssetLocation<Mesh>{
                .containerPath = path,
                .index = meshIndex
            }),
            dependentAssets | std::ranges::to<std::vector>()
        );

        meshIndex++;
    }
}

std::shared_future<void> AssetManager::loadAsset(AssetID assetId)
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    return std::visit([&]<ManagableAsset T>(AssetHandle<T>& handle) -> std::shared_future<void> {
        loadAsset<T>(assetId);
        return handle.voidFuture;
    },
    m_assetHandles.at(assetId));
}

void AssetManager::unloadAsset(AssetID assetId)
{
    std::unique_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    std::visit([&]<ManagableAsset T>(AssetHandle<T>& handle) {
        assert(handle.future.valid());
        assert(handle.loadCount > 0);
        if (handle.loadCount > 1) {
            --handle.loadCount;
            return;
        }

        // TODO: Release pending loads without blocking.
        auto pending = handle.future;
        lock.unlock();
        pending.wait();
        lock.lock();
        if (--handle.loadCount != 0)
            return;

        if constexpr (std::same_as<T, gfx::Texture>) {
            if (handle.loadStatus.load() == LoadStatus::loaded)
                removeTexture(assetId);
        }
        auto retired = std::move(handle.future);
        handle.voidFuture = {};
        handle.loadStatus.store(LoadStatus::unloaded);
        lock.unlock();
        // Loaded objects may release child leases when their futures are destroyed.
    }, m_assetHandles.at(assetId));
}

AssetManager::~AssetManager()
{
    // Retire parents before children while every registration is still available.
    auto retire = [&]<typename T>() {
        for (auto& [id, value] : m_assetHandles) {
            auto* record = std::get_if<AssetHandle<T>>(&value);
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

    return std::visit([]<ManagableAsset T>(const AssetHandle<T>& handle) -> std::string_view {
        return handle.name;
    }, vHandle);
}

std::span<const AssetID> AssetManager::assetDependencies(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetHandle<T>& handle) -> std::span<const AssetID> {
        return handle.dependentAssets;
    }, vHandle);
}

std::optional<VAssetLocation> AssetManager::assetLocation(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetHandle<T>& handle) -> std::optional<VAssetLocation> {
        return handle.location;
    }, vHandle);
}

uint32_t AssetManager::assetLoadCount(AssetID assetId) const
{
    std::scoped_lock lock(m_registeredAssetsMutex);
    assert(isValidAssetId(assetId));
    const VAssetHandle& vHandle = m_assetHandles.at(assetId);

    return std::visit([]<ManagableAsset T>(const AssetHandle<T>& handle) -> uint32_t {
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
        std::visit([&]<ManagableAsset T>(const AssetHandle<T>& handle) {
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

    return std::visit([]<ManagableAsset T>(const AssetHandle<T>& handle) -> bool {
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
