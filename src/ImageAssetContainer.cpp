#include "ImageAssetContainer.hpp"
#include "AssetContainerBase.hpp"

#include <filesystem>
#include <fstream>

namespace GE
{

namespace
{

std::vector<std::byte> readBinaryFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("failed to open file: " + path.string());

    const std::size_t size = std::filesystem::file_size(path);
    std::vector<std::byte> bytes(size);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    if (!file)
        throw std::runtime_error("failed to read file: " + path.string());
    return bytes;
}

} // namespace

ImageAssetContainer::ImageAssetContainer(std::filesystem::path path)
    : AssetContainerBase(std::move(path))
    , m_encodedBytes(readBinaryFile(AssetContainerBase::path()))
{
}

std::span<const std::byte> ImageAssetContainer::encodedBytes() const
{
    return m_encodedBytes;
}

}
