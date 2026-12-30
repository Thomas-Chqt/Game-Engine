#pragma once

#include <filesystem>

namespace GE
{

class AssetContainerBase
{
public:
    AssetContainerBase() = delete;
    AssetContainerBase(const AssetContainerBase&) = delete;
    AssetContainerBase(AssetContainerBase&&) = delete;

    explicit AssetContainerBase(std::filesystem::path);

    const std::filesystem::path& path() const;

    virtual ~AssetContainerBase() = default;

private:
    std::filesystem::path m_path;

public:
    AssetContainerBase& operator = (const AssetContainerBase&) = delete;
    AssetContainerBase& operator = (AssetContainerBase&&) = delete;
};

}
