#include "iostore.hpp"
#include "oodle.hpp"

#include <algorithm>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace bg {
namespace {

constexpr uint32_t none = UINT32_MAX;

void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(std::string("IoStore: ") + why);
}

struct Reader {
    std::span<const uint8_t> bytes;

    Reader take(uint64_t n) {
        check(n <= bytes.size(), "truncated TOC");
        auto data = bytes.first(static_cast<size_t>(n));
        bytes = bytes.subspan(data.size());
        return {data};
    }

    uint64_t little(size_t width) {
        auto data = take(width).bytes;
        uint64_t n = 0;
        for (size_t i = 0; i < width; ++i) n |= uint64_t(data[i]) << (8 * i);
        return n;
    }
    uint32_t u32() { return static_cast<uint32_t>(little(4)); }

    // Chunk ranges use two big-endian 40-bit fields, unlike block offsets.
    uint64_t rangeField() {
        uint64_t n = 0;
        for (auto b : take(5).bytes) n = n * 256 + b;
        return n;
    }

    std::string_view text(size_t n) {
        return {reinterpret_cast<const char*>(take(n).bytes.data()), n};
    }
    std::string_view name() {
        uint32_t n = u32();
        check(n > 0 && n <= 4096, "invalid or unsupported directory string length");
        auto str = text(n);
        check(str.find('\0') == n - 1, "invalid directory string");
        return str.substr(0, n - 1);
    }
};

// The directory index stores sibling links, not a sorted list of full paths.
std::vector<Chunk> directory(Reader in, Reader ranges) {
    check(in.name() == "../../../", "unexpected mount point");
    struct Dir { uint32_t name, child, sibling, file; };
    struct File { uint32_t name, next, chunk; };
    const auto dirCount = in.u32();
    check(dirCount && dirCount <= in.bytes.size() / 16, "invalid directory count");
    std::vector<Dir> dirs(dirCount);
    for (auto& d : dirs) d = {in.u32(), in.u32(), in.u32(), in.u32()};
    check(dirs[0].name == none && dirs[0].sibling == none, "invalid root");

    const auto fileCount = in.u32();
    check(fileCount <= in.bytes.size() / 12, "invalid file count");
    std::vector<File> files(fileCount);
    for (auto& f : files) f = {in.u32(), in.u32(), in.u32()};

    const auto nameCount = in.u32();
    check(nameCount <= in.bytes.size() / 6, "invalid name count");
    std::vector<std::string_view> names(nameCount);
    for (auto& name : names) {
        name = in.name();
        check(!name.empty() && name != "." && name != ".." &&
              name.find_first_of("/\\:") == name.npos, "invalid path component");
    }
    check(in.bytes.empty(), "unexpected directory data");

    std::vector<bool> seenDirs(dirCount), seenFiles(fileCount);
    std::vector<Chunk> result;
    result.reserve(fileCount);
    auto visit = [&](auto&& self, uint32_t idx, std::string path, unsigned depth) -> void {
        check(depth <= 128, "excessive directory depth");
        check(idx < dirCount && !seenDirs[idx], "invalid directory link");
        seenDirs[idx] = true;
        const auto& dir = dirs[idx];
        if (idx) {
            check(dir.name < nameCount, "invalid directory name index");
            path += names[dir.name];
            path += '/';
        }
        for (auto i = dir.file; i != none; i = files[i].next) {
            check(i < fileCount && !seenFiles[i], "invalid file link");
            seenFiles[i] = true;
            const auto& file = files[i];
            check(file.name < nameCount, "invalid file name index");
            check(file.chunk < ranges.bytes.size() / 10, "invalid chunk index");
            Reader range{ranges.bytes.subspan(10ull * file.chunk, 10)};
            result.push_back({path + std::string(names[file.name]), file.chunk,
                              range.rangeField(), range.rangeField()});
        }
        for (auto i = dir.child; i != none; i = dirs[i].sibling)
            self(self, i, path, depth + 1);
    };
    visit(visit, 0, {}, 0);
    check(result.size() == fileCount && std::find(seenDirs.begin(), seenDirs.end(), false) == seenDirs.end(),
          "unreachable directory entries");
    std::sort(result.begin(), result.end(), [](auto& a, auto& b) { return a.index < b.index; });
    return result;
}

} // namespace

IoStore::IoStore(const std::filesystem::path& utoc) : ucas_(utoc) {
    ucas_.replace_extension(".ucas");
    std::ifstream toc(utoc, std::ios::binary | std::ios::ate);
    if (!toc) throw std::runtime_error("Cannot open TOC " + utoc.string());
    const auto length = toc.tellg();
    check(length >= 144 && length <= 128 * 1024 * 1024, "unexpected TOC size");
    std::vector<uint8_t> data(static_cast<size_t>(length));
    toc.seekg(0);
    check(bool(toc.read(reinterpret_cast<char*>(data.data()), length)), "cannot read TOC");
    Reader in{data};
    auto header = in.take(144);
    check(header.text(16) == "-==--==--==--==-", "bad TOC magic");
    check(header.u32() == 8 && header.u32() == 144, "expected TOC v8");
    const auto chunks = header.u32();
    const auto blocks = header.u32();
    check(header.u32() == 12, "unexpected compression record size");
    const auto methods = header.u32();
    const auto methodLength = header.u32();
    blockSize_ = header.u32();
    check(blockSize_ && blockSize_ <= 0xFFFFFF, "invalid block size");
    const auto dirSize = header.u32();
    check(header.u32() == 1, "multipart containers are unsupported");
    header.take(24); // Container ID and key GUID.
    const auto flags = header.u32();
    check(!(flags & 2), "encrypted containers are unsupported");
    check(!(flags & 4), "signed containers are unsupported");
    check((flags & 8) && dirSize, "container has no directory index");
    const auto seeds = header.u32();
    header.take(8); // Partition size.
    const auto overflow = header.u32();

    in.take(12ull * chunks); // Chunk IDs
    auto ranges = in.take(10ull * chunks);
    in.take(4ull * seeds + 4ull * overflow); // Perfect hash tables
    auto records = in.take(12ull * blocks);
    check(methods <= 1 && (!methods || methodLength == 32), "unsupported method table");
    if (methods) check(in.text(methodLength).substr(0, 6) == std::string_view("Oodle\0", 6),
                       "expected Oodle compression");
    files_ = directory(in.take(dirSize), ranges);
    check(in.bytes.size() == 24ull * chunks, "unexpected v8 chunk metadata length");

    const auto physicalSize = std::filesystem::file_size(ucas_);
    blocks_.reserve(blocks);
    uint64_t end = 0;
    for (uint32_t i = 0; i < blocks; ++i) {
        const auto physical = records.little(5);
        auto stored = static_cast<uint32_t>(records.little(3));
        auto raw = static_cast<uint32_t>(records.little(3));
        const auto method = records.little(1);
        check(physical >= end && physical + stored <= physicalSize, "invalid block offset in UCAS");
        check(stored && raw && raw <= blockSize_ && method <= methods && (method || raw == stored),
              "invalid compression block");
        blocks_.push_back({physical, stored, raw, method != 0});
        end = physical + stored;
    }
    // Boltgun 2 aligns every chunk to a block and pads only the last block.
    for (const Chunk& chunk : files_) {
        check(chunk.size && chunk.offset % blockSize_ == 0 &&
              chunk.offset + chunk.size <= uint64_t(blocks) * blockSize_, "invalid chunk range");
    }
}

std::vector<uint8_t> IoStore::read(const Chunk& chunk) const {
    auto it = std::lower_bound(files_.begin(), files_.end(), chunk.index,
                               [](auto& file, uint32_t index) { return file.index < index; });
    check(it != files_.end() && it->index == chunk.index && it->path == chunk.path &&
          it->offset == chunk.offset && it->size == chunk.size, "unknown chunk");
    std::ifstream input(ucas_, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open UCAS " + ucas_.string());
    std::vector<uint8_t> result(static_cast<size_t>(chunk.size));
    std::vector<uint8_t> packed;
    auto remaining = std::span<uint8_t>(result);
    auto i = static_cast<size_t>(chunk.offset / blockSize_);
    while (!remaining.empty()) {
        const auto& b = blocks_.at(i++);
        check(b.raw == std::min<size_t>(blockSize_, remaining.size()), "chunk/block size mismatch");
        auto dst = remaining.first(b.raw);
        if (b.oodle) packed.resize(b.stored);
        uint8_t* buffer = b.oodle ? packed.data() : dst.data();
        input.seekg(static_cast<std::streamoff>(b.physical));
        check(bool(input.read(reinterpret_cast<char*>(buffer), b.stored)), "short UCAS read");
        if (b.oodle) decompress_oodle(packed, dst);
        remaining = remaining.subspan(b.raw);
    }
    return result;
}

} // namespace bg
