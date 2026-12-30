#pragma once
#include "pak.hpp"
#include <array>

namespace bg {
struct Placement {
    std::string kind, name;
    float x, y, z, pitch, yaw, roll, sx, sy, sz;
    uint32_t door=0; // Container 1–13, gate 105–118, Ambull 200.
    std::array<float,6> end{}; // Open position and rotation in the same world frame.
};

// UE world units (cm) and FRotator angles (degrees) in the original map frame.
std::vector<Placement> placements(const Pak& pak);

// Only structural meshes. Each placement is a 100 cm cube, including inclined
// slabs for the stair runs. Names still identify the source mesh.
std::vector<Placement> boxes(const Pak& pak, const std::vector<Placement>& input);
} // namespace bg
