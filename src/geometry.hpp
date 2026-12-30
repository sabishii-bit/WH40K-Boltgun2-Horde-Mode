#pragma once
#include "pak.hpp"
#include <array>

namespace bg {
class Package;
struct Prop;
struct Placement {
    std::string kind, name;
    float x, y, z, pitch, yaw, roll, sx, sy, sz;
    uint32_t door=0; // Container 1–13, gate 105–118, Ambull 200.
    std::array<float,6> end{}; // Open position and rotation in the same world frame.
    int32_t owner=0; // Map export of the prop owning this light.
    std::string inheritedMesh{}; // Mesh supplied by a Blueprint instead of the level.
};

// Compose the full attachment chain in the source map's coordinate frame.
Placement component_transform(const Package& map, const std::vector<Prop>& fields);

// UE world units (cm) and FRotator angles (degrees) in the original map frame.
std::vector<Placement> placements(const Pak& pak);

// Only structural meshes. Each placement is a 100 cm cube, including inclined
// slabs for the stair runs. Names still identify the source mesh.
std::vector<Placement> boxes(const Pak& pak, const std::vector<Placement>& input);
} // namespace bg
