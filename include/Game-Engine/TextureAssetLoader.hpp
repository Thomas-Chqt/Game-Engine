#pragma once

#include "Game-Engine/AssetLoader.hpp"

namespace GE
{

template<>
std::shared_ptr<gfx::Texture> AssetLoader<gfx::Texture>::load(const TextureDefinition&, AssetLoadContext&);

}
