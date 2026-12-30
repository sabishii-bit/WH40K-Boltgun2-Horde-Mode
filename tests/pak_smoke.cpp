#include "pak.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

// Optional integration test. Reads local game packages into memory only.
int main(int argc, char** argv) try {
    if (argc != 3) {
        std::cerr << "usage: pak_smoke <Boltgun.pak> <Boltgun2.pak>\n";
        return 2;
    }
    bg::Pak first(argv[1]), second(argv[2]);
    if (first.version() != 11 || second.version() != 12) throw std::runtime_error("unexpected version");
    for (auto pak : {&first, &second}) {
        std::cout << "v" << pak->version() << ": " << pak->files().size() << " files\n";
    }
    std::size_t game_packages = 0;
    bool found_map = false, found_mode = false;
    for (const auto& file : first.files()) {
        if (file.path.find("Horde") == std::string::npos) continue;
        if (!file.path.ends_with(".uasset") && !file.path.ends_with(".umap") &&
            !file.path.ends_with(".uexp")) continue;
        auto bytes = first.read(file);
        if (bytes.empty() || bytes.size() != file.size) throw std::runtime_error(file.path);
        if (!file.path.ends_with(".uexp")) {
            constexpr unsigned char magic[] = {0xc1, 0x83, 0x2a, 0x9e};
            if (bytes.size() < 4 || !std::equal(magic, magic + 4, bytes.begin()))
                throw std::runtime_error("invalid UE4 package magic " + file.path);
        }
        found_map |= file.path == "Boltgun/Content/Maps/_DLC/Horde/Horde_1.umap";
        found_mode |= file.path == "Boltgun/Content/BP_GameMode_HordeGamplay.uasset";
        ++game_packages;
    }
    if (!found_map || !found_mode) throw std::runtime_error("arena or mode not found");
    std::cout << game_packages << " Horde entries decoded\n";
    for (const auto& file : second.files()) {
        if (file.path == "Boltgun2/Config/DefaultEngine.ini") {
            if (second.read(file).empty()) throw std::runtime_error("empty config");
            return 0;
        }
    }
    throw std::runtime_error("sequel config missing");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
