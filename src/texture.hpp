#pragma once
#include "pak.hpp"

namespace bg {
struct Texture {
    std::uint32_t width{}, height{};
    std::vector<std::uint8_t> rgba;
};

// Prefer the largest cooked mip within the budget on the long axis. Single
// mip UI images such as the loading card can retain their native resolution.
Texture read_texture(const Pak& pak, const std::string& fullPath, uint32_t maxSide = 256);

// ImportBufferAsTexture2D imports PNGs as sRGB. Encode linear samples before
// transport so a shader sees the original values after sRGB sampling.
void encode_data_texture(Texture& image, bool repackMask);
} // namespace bg
