#pragma once
#include "geometry.hpp"
#include <iosfwd>

namespace bg {
// Estimate local fill color from the source's cooked HQ lightmap atlases.
// Emit an empty table if that optional data uses an unsupported layout.
void write_bounce(std::ostream&,const Pak&,const std::vector<Placement>& objects);
}
