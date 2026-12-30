#pragma once
#include "pak.hpp"

namespace bg {
// In-memory 16-bit PCM WAVs for the normal countdown, boss countdown and
// round-complete UI cues, in that order. No playback or file output.
std::array<std::vector<uint8_t>,3> stingers(const Pak& pak, const std::filesystem::path& archive);
}
