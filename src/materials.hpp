#pragma once
#include "geometry.hpp"
#include <map>

namespace bg {
// Original mesh name -> primary base-color texture package. Meshes with
// procedural materials or no matching color texture have no entry.
std::map<std::string, std::string> materials(const Pak& pak, const std::vector<Placement>& objects);
} // namespace bg
