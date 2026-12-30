#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bg {

struct Chunk {
    std::string path;
    uint32_t index;
    uint64_t offset, size; // Logical, uncompressed byte range.
};

// Read-only support for the single-partition, indexed v8 container in Boltgun 2.
class IoStore {
public:
    explicit IoStore(const std::filesystem::path& utoc);
    const std::vector<Chunk>& files() const { return files_; }
    std::vector<uint8_t> read(const Chunk& chunk) const;

private:
    struct Block {
        uint64_t physical;
        uint32_t stored, raw;
        bool oodle;
    };
    std::filesystem::path ucas_;
    uint32_t blockSize_;
    std::vector<Block> blocks_;
    std::vector<Chunk> files_;
};

} // namespace bg
