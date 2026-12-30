#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <istream>

namespace bg {
std::vector<std::string> readNames(std::istream& in);

// Qualified reflected names from Boltgun 2's uncompressed global script chunk.
// Registration alone does not tell us whether a function has a working body.
class Scripts {
public:
    explicit Scripts(const std::filesystem::path& global_ucas);
    bool contains(const std::string& path) const { return paths_.count(path) != 0; }
    const std::unordered_map<std::uint64_t, std::string>& names() const { return names_; }

private:
    std::unordered_map<std::uint64_t, std::string> names_;
    std::unordered_set<std::string> paths_;
};

} // namespace bg
