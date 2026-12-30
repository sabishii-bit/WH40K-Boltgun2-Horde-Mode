#pragma once
#include "pak.hpp"
#include <map>
#include <string>
#include <vector>

namespace bg {
// Only references into the installed PAK. Images are decoded on the scene pipe.
struct Frame {
    float seconds{};
    std::vector<uint32_t> directions;
};
struct ActorArt {
    float size{}, height{}, radius{}, health{}, speed{};
    uint32_t toughness{};
    std::map<std::string,std::vector<Frame>> sequences;
    std::map<std::string,uint32_t> textures;
};
ActorArt boss_art(const Pak& pak);
}
