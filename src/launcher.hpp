#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace bg {
inline constexpr char loaderHash[]="1683F2F24E06AF25B309AEF22AE9D01B49C2FA0FD1604F2F83587ADEE4ED18FC";
// Uppercase SHA-256 of a regular file, read in bounded chunks.
std::string sha256(const std::filesystem::path& file);

// target is the Boltgun 2 game root. Actions are "status", "apply" and
// "restore". Returns "original" or "patched", throws for unknown files.
std::string launcher(const std::filesystem::path& target, std::string_view action);
}
