#pragma once
#include "package.hpp"
#include "iostore.hpp"
#include <ostream>
#include <map>

namespace bg {
struct Enemy {
    std::string type;
    int cost=1, units=0;
    float weight=1;
};
struct Wave {
    std::string name;
    int budget=0;
    std::vector<Enemy> enemies;
};
struct Round {
    float delay;
    std::vector<Wave> waves;
    bool boss=false;
    std::string reward;
};
struct Horde {
    float countdown;
    std::vector<Round> rounds;
    float distance{},skybox{};
    std::array<float,4> tint{};
};
Horde load_horde(const Pak& pak);
void write_lua(std::ostream& out, const Horde& game, const IoStore& target);
}
