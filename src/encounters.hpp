#pragma once
#include "pak.hpp"
#include <iosfwd>

namespace bg {
// Append the one-shot player-presence encounters after the arena table.
// Boxes are centre + half-extents. Spawner and corpse points use floor Z.
void write_encounters(std::ostream& out, const Pak& pak);
}
