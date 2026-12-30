#pragma once

#include "AssetContainerBase.hpp"

#include <filesystem>
#include <span>
#include <vector>

namespace GE
{

class ImageAssetContainer final : public AssetContainerBase
{
public:
    ImageAssetContainer() = delete;
    ImageAssetContainer(const ImageAssetContainer&) = delete;
    ImageAssetContainer(ImageAssetContainer&&) = delete;

    explicit ImageAssetContainer(std::filesystem::path);

    std::span<const std::byte> encodedBytes() const;

    ~ImageAssetContainer() override = default;

private:
    std::vector<std::byte> m_encodedBytes;

public:
    ImageAssetContainer& operator=(const ImageAssetContainer&) = delete;
    ImageAssetContainer& operator=(ImageAssetContainer&&) = delete;
};

}
