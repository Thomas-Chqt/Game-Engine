#pragma once

#include "Game-Engine/AssetLoader.hpp"

namespace GE
{

template<>
std::shared_ptr<Material> AssetLoader<Material>::load(const MaterialDefinition&, AssetLoadContext&);

}
