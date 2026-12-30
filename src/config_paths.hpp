#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace bg {
// source.ini contains the UTF-8 path to the archive. Keep Windows paths wide everywhere
// else so the patcher and reader do not depend on the current ANSI code page.
inline std::string utf8Path(const std::filesystem::path& path) {
    const auto bytes=path.u8string();
    return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
}

inline std::filesystem::path configPath(std::string_view line) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    if (line.empty() || line.find_first_of("\r\n\0",0,3)!=std::string_view::npos)
        throw std::runtime_error("Invalid path in source.ini. Reinstall Horde Mode.");
    const std::filesystem::path path(std::u8string(line.begin(),line.end()));
    if (utf8Path(path)!=line)
        throw std::runtime_error("Invalid UTF-8 in source.ini. Reinstall Horde Mode.");
    return path;
}
}
