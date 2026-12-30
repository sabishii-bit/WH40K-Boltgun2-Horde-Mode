#pragma once
#include "geometry.hpp"
#include <iosfwd>
#include <string_view>

namespace bg {
// The renderer and routing grid use the same static collision filter.
// Movable door leaves have their own collision regardless of mesh name.
bool collidable(std::string_view name);

// Emit the largest connected walkable region in map space at floor level.
// Lua indices are 1-based. arena.gates[id] lists nodes blocked until the
// corresponding door opens.
void write_navigation(std::ostream& out, const std::vector<Placement>& blocks,
                      const Pak& pak, const std::vector<Placement>& objects);
}
