#pragma once
#include <cstdint>
#include <span>

namespace bg {
void decompress_oodle(std::span<const uint8_t> source, std::span<uint8_t> dest);
}
