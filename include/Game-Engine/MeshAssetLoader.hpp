#pragma once

#include "Game-Engine/AssetLoader.hpp"

namespace GE
{

template<>
std::shared_ptr<Mesh> AssetLoader<Mesh>::load(const MeshDefinition&, AssetLoadContext&);

}
