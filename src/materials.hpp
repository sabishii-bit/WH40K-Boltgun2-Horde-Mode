#pragma once
#include "geometry.hpp"
#include <map>

namespace bg {
struct MaterialSection {
    uint32_t first{}, count{}; // Offset and length in the LOD0 index buffer.
    std::string color, normal, mask;
    std::array<float,4> tint{1,1,1,1}, glow{};
    float brightness=1.f, roughness=1.f;
};
struct MaterialBatch {
    std::vector<MaterialSection> sections;
    std::vector<size_t> instances; // Within this mesh's placements in level order.
    bool castsShadow=true;
};

// Keep instances with distinct overrides separate. Additive shafts and
// occlusion helpers cannot be drawn with opaque arena materials.
std::map<std::string, std::vector<MaterialBatch>> materials(
    const Pak& pak, const std::vector<Placement>& objects);
} // namespace bg
