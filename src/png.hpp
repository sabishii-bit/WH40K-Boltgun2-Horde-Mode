#pragma once
#include "texture.hpp"

namespace bg {
std::vector<uint8_t> png(const Texture& image,bool alpha=false);
}
