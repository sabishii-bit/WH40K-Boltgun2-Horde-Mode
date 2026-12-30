#pragma once
#include "geometry.hpp"
#include <iosfwd>

namespace bg {
void write_shafts(std::ostream&, const Pak&, const std::vector<Placement>&);
}
