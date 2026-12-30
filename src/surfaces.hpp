#pragma once
#include "geometry.hpp"
#include <map>
#include <span>

namespace bg {
// Local-space, LOD0 render data. Instances share one surface per mesh name.
struct Surface {
    struct Vertex {
        float x, y, z, nx, ny, nz, u, v;
        float tx, ty, tz, handedness;
    };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

// Read directly from the local game at runtime. Unsupported meshes are absent.
std::map<std::string, Surface> surfaces(const Pak& pak, const std::vector<Placement>& objects);

namespace detail {
Surface lod0(std::span<const uint8_t> tail);
}
} // namespace bg
