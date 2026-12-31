#pragma once
#include "pak.hpp"
#include <iosfwd>

namespace bg {
// Append teleport-safe zones, one-shot player-presence encounters, Horde
// death pickup pools and attack settings keyed by the sequel's enemy tag.
// Ground zones use the query origin, flying zones the baked trace height.
// Boxes are centre + half-extents. Spawner and corpse points use floor Z.
void write_encounters(std::ostream& out, const Pak& pak);
}
