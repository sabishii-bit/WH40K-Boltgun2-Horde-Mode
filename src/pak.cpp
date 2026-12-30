#include "pak.hpp"
#include "oodle.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <span>
#include <stdexcept>
#include <utility>

namespace bg {
namespace {
using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
constexpr std::uint64_t footer_size = 221;
constexpr std::uint64_t max_index_bytes = 128ull << 20;
constexpr std::uint64_t max_entry_bytes = 512ull << 20;

void require(bool valid, const char* why) {
    if (!valid) throw std::runtime_error(std::string("PAK: ") + why);
}

struct Cursor {
    View rest;

    View take(std::size_t count) {
        require(count <= rest.size(), "truncated data");
        auto head = rest.first(count);
        rest = rest.subspan(count);
        return head;
    }

    template<class T> T number() {
        static_assert(std::endian::native == std::endian::little);
        T n;
        std::memcpy(&n, take(sizeof(T)).data(), sizeof(T));
        return n;
    }

    // V11 stores FString with its terminator. V12 omits it in directory names.
    std::string name() {
        auto count = number<std::uint32_t>();
        require(count <= 4096, "unsupported wide or oversized name");
        if (!count) return {};
        auto bytes = take(count);
        if (!bytes.back()) bytes = bytes.first(count - 1);
        require(std::find(bytes.begin(), bytes.end(), 0) == bytes.end(), "NUL in name");
        std::string s(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        std::replace(s.begin(), s.end(), '\\', '/');
        return s;
    }
};

Bytes read_at(std::ifstream& in, std::uint64_t limit, std::uint64_t offset, std::uint64_t size) {
    require(offset <= limit && size <= limit - offset, "read outside section");
    Bytes data(static_cast<std::size_t>(size));
    in.seekg(static_cast<std::streamoff>(offset));
    if (size) in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
    require(in.good(), "failed to read file");
    return data;
}

std::uint64_t header_size(const Entry& e) {
    return 53 + (e.method ? 4 + 16ull * e.blocks : 0);
}

Entry decode(std::string path, View table, std::uint32_t position, std::uint64_t limit) {
    require(position < table.size(), "invalid or non-compact file entry");
    Cursor item{table.subspan(position)};
    const auto bits = item.number<std::uint32_t>();
    require(!(bits & (1u << 22)), "encrypted entries unsupported");
    // Low 6 bits encode the block size. 63 means a full uint32 follows.
    // The local header supplies the exact block ranges when the file is read.
    if ((bits & 63) == 63) item.take(4);
    auto field = [&](unsigned bit) -> std::uint64_t {
        return (bits & (1u << bit)) ? item.number<std::uint32_t>() : item.number<std::uint64_t>();
    };
    Entry e;
    e.path = std::move(path);
    e.method = (bits >> 23) & 63;
    e.blocks = (bits >> 6) & 65535;
    e.offset = field(31);
    e.size = field(30);
    e.packed_size = e.method ? field(29) : e.size;
    require((e.method == 0) == (e.blocks == 0), "invalid block count");
    require(e.offset <= limit && header_size(e) <= limit - e.offset &&
            e.packed_size <= limit - e.offset - header_size(e), "file extent past data section");
    return e;
}
} // namespace

Pak::Pak(const std::filesystem::path& pak) : path_(pak) {
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open PAK " + pak.string());
    const auto length = std::filesystem::file_size(path_);
    require(length >= footer_size, "truncated footer");
    const auto end = length - footer_size;
    auto footer_data = read_at(in, length, end, footer_size);
    Cursor footer{footer_data};
    footer.take(16); // Key GUID.
    require(!footer.number<std::uint8_t>(), "encrypted index unsupported");
    require(footer.number<std::uint32_t>() == 0x5A6F12E1, "invalid footer magic");
    version_ = footer.number<std::uint32_t>();
    require(version_ == 11 || version_ == 12, "expected version 11 or 12");
    index_offset_ = footer.number<std::uint64_t>();
    const auto index_size = footer.number<std::uint64_t>();
    require(index_size <= max_index_bytes, "oversized index");
    footer.take(20); // Index digest.
    for (auto& name : methods_) {
        auto field = footer.take(32);
        name.assign(field.begin(), std::find(field.begin(), field.end(), 0));
    }

    auto primary = read_at(in, end, index_offset_, index_size);
    Cursor index{primary};
    auto root = index.name();
    if (root.starts_with("../../../")) root.erase(0, 9);
    const auto count = index.number<std::uint32_t>();
    require(count <= 1'000'000, "oversized file count");
    index.take(8); // Path hash seed.
    if (index.number<std::uint32_t>()) index.take(36); // Skip path hash index descriptor.
    require(index.number<std::uint32_t>() == 1, "missing full directory index");
    const auto dir_offset = index.number<std::uint64_t>();
    const auto dir_size = index.number<std::uint64_t>();
    require(dir_size <= max_index_bytes, "oversized directory index");
    index.take(20);
    const auto encoded = index.take(index.number<std::uint32_t>());
    require(index.number<std::uint32_t>() == 0, "non-compact entries unsupported");

    auto directory = read_at(in, end, dir_offset, dir_size);
    Cursor dirs{directory};
    const auto dir_count = dirs.number<std::uint32_t>();
    entries_.reserve(count);
    for (std::uint32_t i = 0; i < dir_count; ++i) {
        auto dir = root + dirs.name();
        if (dir == "/") dir.clear();
        const auto names = dirs.number<std::uint32_t>();
        require(names <= count - entries_.size(), "inconsistent entry count");
        for (std::uint32_t j = 0; j < names; ++j) {
            auto path = dir + dirs.name();
            require(!path.empty() && path.front() != '/' && path.find("../") == std::string::npos &&
                    path.find(':') == std::string::npos, "invalid relative path");
            auto e = decode(std::move(path), encoded, dirs.number<std::uint32_t>(), index_offset_);
            require(e.method <= methods_.size(), "invalid compression method index");
            entries_.push_back(std::move(e));
        }
    }
    require(entries_.size() == count && dirs.rest.empty(), "incomplete directory index");
    by_path_.reserve(count);
    for (const auto& entry : entries_) by_path_.try_emplace(entry.path, &entry);
}

const Entry* Pak::find(std::string_view path) const {
    const auto it = by_path_.find(path);
    return it == by_path_.end() ? nullptr : it->second;
}

std::vector<std::uint8_t> Pak::read(const Entry& e) const {
    require(e.size <= max_entry_bytes && e.packed_size <= max_entry_bytes && e.blocks <= 65535,
            "oversized entry");
    require(e.method <= methods_.size(), "invalid compression method index");
    if (e.method && methods_[e.method - 1] != "Oodle")
        throw std::runtime_error("PAK: unsupported compression " + methods_[e.method - 1] + " in " + e.path);
    std::ifstream in(path_, std::ios::binary);
    require(in.good(), "cannot reopen file");
    const auto head = header_size(e);
    auto local = read_at(in, index_offset_, e.offset, head);
    Cursor header{local};
    header.take(8); // Placeholder offset.
    require(header.number<std::uint64_t>() == e.packed_size &&
            header.number<std::uint64_t>() == e.size &&
            header.number<std::uint32_t>() == e.method, "entry metadata mismatch");
    header.take(20);
    if (e.method) require(header.number<std::uint32_t>() == e.blocks, "block count mismatch");
    Cursor ranges{header.take(16ull * e.blocks)};
    require(!header.number<std::uint8_t>(), "encrypted or deleted entry unsupported");
    const auto block_size = header.number<std::uint32_t>();
    if (!e.method) {
        require(e.packed_size == e.size, "invalid stored entry size");
        return read_at(in, index_offset_, e.offset + head, e.size);
    }
    require(block_size && e.size && (e.size - 1) / block_size + 1 == e.blocks, "invalid block size");
    const auto data = read_at(in, index_offset_, e.offset + head, e.packed_size);
    Bytes output(static_cast<std::size_t>(e.size));
    auto out = std::span(output);
    auto expected = head;
    while (!ranges.rest.empty()) {
        auto start = ranges.number<std::uint64_t>();
        auto end = ranges.number<std::uint64_t>();
        require(start == expected && end > start && end <= head + data.size(), "invalid block extent");
        auto block = out.first(std::min<std::size_t>(block_size, out.size()));
        decompress_oodle(View(data).subspan(start - head, end - start), block);
        out = out.subspan(block.size());
        expected = end;
    }
    require(expected == head + data.size() && out.empty(), "incomplete compressed payload");
    return output;
}
} // namespace bg
