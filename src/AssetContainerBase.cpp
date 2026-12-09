#include "AssetContainerBase.hpp"

namespace GE
{

AssetContainerBase::AssetContainerBase(std::filesystem::path path)
    : m_path(std::move(path))
{
}

const std::filesystem::path& AssetContainerBase::path() const
{
    return m_path;
}

}
