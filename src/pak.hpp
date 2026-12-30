#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bg {

struct Entry {
    std::string path;
    std::uint64_t offset{}; // Position of the local FPakEntry header.
    std::uint64_t size{};   // Uncompressed bytes.
    std::uint64_t packed_size{};
    std::uint32_t method{};
    std::uint32_t blocks{};
};

// Read-only, full-directory-index PAK reader for the two installed games.
class Pak {
public:
    explicit Pak(const std::filesystem::path& pak);
    Pak(const Pak&) = delete;
    Pak& operator=(const Pak&) = delete;
    const std::vector<Entry>& files() const noexcept { return entries_; }
    const Entry* find(std::string_view path) const;
    std::vector<std::uint8_t> read(const Entry& entry) const;
    std::uint32_t version() const noexcept { return version_; }

private:
    std::filesystem::path path_;
    std::vector<Entry> entries_;
    // Both the views and the pointers refer to the completed, immutable directory.
    std::unordered_map<std::string_view, const Entry*> by_path_;
    std::array<std::string, 5> methods_{};
    std::uint32_t version_{};
    std::uint64_t index_offset_{};
};

} // namespace bg
