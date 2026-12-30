#include "oodle.hpp"
#include <stdexcept>

// Local, statically linked entry point from decoder/src/lib.rs. Oodle is the
// compression method stored in the Unreal archive, not a DLL dependency.
extern "C" bool boltgun_decode_block(const uint8_t*, std::size_t, uint8_t*, std::size_t) noexcept;

namespace bg {
void decompress_oodle(std::span<const uint8_t> source, std::span<uint8_t> dest) {
    if (!boltgun_decode_block(source.data(),source.size(),dest.data(),dest.size()))
        throw std::runtime_error("Unsupported or damaged compressed game archive block.");
}
}
