#pragma once
#include "pak.hpp"

namespace bg {
struct Texture {
    std::uint32_t width{}, height{};
    std::vector<std::uint8_t> rgba;
};

// Read the largest cooked mip up to 256px on the long axis from a source
// Texture2D package (Boltgun/Content/.../*.uasset). No asset files are written.
Texture read_texture(const Pak& pak, const std::string& fullPath);
} // namespace bg
