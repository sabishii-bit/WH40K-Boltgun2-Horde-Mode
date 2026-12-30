#pragma once

#include <filesystem>
#include <vector>

namespace bg {
struct SteamPaths {
    std::vector<std::filesystem::path> sources, targets;
};

// Roots are Steam client or library directories, one level above steamapps.
SteamPaths scanSteamLibraries(const std::vector<std::filesystem::path>& steamRoots);
SteamPaths findSteamGames();
}
