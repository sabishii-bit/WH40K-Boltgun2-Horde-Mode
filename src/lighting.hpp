#pragma once
#include <iosfwd>

namespace bg {
class Pak;

// Resolve placed components against their cooked Blueprint defaults.
// Emit map-space lights and local accents for the generated Horde runtime.
void write_lighting(std::ostream& out, const Pak& pak);
}
