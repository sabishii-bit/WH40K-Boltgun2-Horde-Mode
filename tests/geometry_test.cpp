#include "geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <numbers>
#include <set>
#include <stdexcept>

namespace {
void check_door(const bg::Placement& p) {
    constexpr float pitches[]={-95,-94.5f,-94,-94,-95,-92.5f,-94,-94,-95,-97.5f,-95,-94,-95};
    // Independent world-space checks for each opposing pair of gate leaves.
    constexpr float dx[]={239,-239,-239,239,0,0,0,0,-200,200,0,0,-239,239};
    constexpr float dy[]={0,0,0,0,239,-239,240,-240,0,0,-200,200,0,0};
    auto expected=std::array{p.x,p.y,p.z,p.pitch,p.yaw,p.roll};
    if (p.door>=1 && p.door<=13) {
        expected[3]=pitches[p.door-1];
    } else if (p.door>=105 && p.door<=118) {
        expected[0]+=dx[p.door-105];
        expected[1]+=dy[p.door-105];
    } else if (p.door==200) {
        expected[2]-=639;
    } else throw std::runtime_error("Unexpected door ID");
    for (size_t k=0; k<expected.size(); ++k)
        if (!(std::abs(expected[k]-p.end[k])<.01f))
            throw std::runtime_error("Incorrect door motion "+std::to_string(p.door));
}

// Transform a vertical ray into box space, then intersect its three slabs.
// This checks support independently of the transform code used by the parser.
float distance_below(const bg::Placement& origin, const bg::Placement& box) {
    constexpr float rad=std::numbers::pi_v<float>/180;
    const float dx=origin.x-box.x, dy=origin.y-box.y, dz=origin.z-box.z;
    const float sy=std::sin(box.yaw*rad), cy=std::cos(box.yaw*rad);
    const float sp=std::sin(box.pitch*rad), cp=std::cos(box.pitch*rad);
    const float sr=std::sin(box.roll*rad), cr=std::cos(box.roll*rad);
    const float u=cy*dx+sy*dy, v=-sy*dx+cy*dy, w=cp*dz-sp*u;
    float lo=-1e6f, hi=1e6f;
    auto intersect=[&](float pos,float dir,float extent) {
        // Some points sit exactly on shared tile edges. Allow a tenth of a
        // millimetre of tolerance for the cooked float transform.
        if (std::abs(dir)<1e-6f) return std::abs(pos)<=extent+.01f;
        float a=(-extent-pos)/dir,b=(extent-pos)/dir;
        lo=std::max(lo,std::min(a,b));
        hi=std::min(hi,std::max(a,b));
        return hi>=lo;
    };
    if (!intersect(cp*u+sp*dz,-sp,50*box.sx) ||
        !intersect(cr*v-sr*w,cp*sr,50*box.sy) ||
        !intersect(sr*v+cr*w,-cp*cr,50*box.sz) || hi<0) return 1e6f;
    return lo;
}
}

int main(int argc, char** argv) try {
    if (argc!=2) {
        std::cerr<<"usage: geometry_test <Boltgun.pak>\n";
        return 2;
    }
    bg::Pak pak(argv[1]);
    const auto actors=bg::placements(pak);
    const auto geometry=bg::boxes(pak,actors);
    std::map<std::string,int> counts;
    std::set<uint32_t> doors;
    for (const auto& p:actors) {
        ++counts[p.kind];
        if (p.door) {
            if (p.kind!="mesh" || !doors.insert(p.door).second)
                throw std::runtime_error("Duplicate or invalid door placement");
            check_door(p);
        }
        if (p.kind=="mesh") continue;
        if (p.kind=="prop" || p.kind=="button" || p.kind=="switch") {
            // These actors have floor-level pivots, often set into the surface.
            if (!std::isfinite(p.x+p.y+p.z+p.pitch+p.yaw+p.roll+p.sx+p.sy+p.sz))
                throw std::runtime_error("Invalid prop transform "+p.name);
            ++counts[p.name];
            continue;
        }
        float clearance=1e6f;
        for (const auto& b:geometry) clearance=std::min(clearance,distance_below(p,b));
        if (clearance<0) throw std::runtime_error("Embedded placement "+p.name);
        if (p.kind=="player" && std::abs(clearance-92.f)>.1f)
            throw std::runtime_error("Player start height changed");
        if (p.kind=="spawn" && p.name.find("Flying")!=std::string::npos) {
            ++counts["flying"];
            if (clearance<1000 || clearance>3000) throw std::runtime_error("Bad flying spawn "+p.name);
        } else if (clearance>500) throw std::runtime_error("Unsupported placement "+p.name);
    }
    if (counts["mesh"]!=6482 || doors.size()!=28 || counts["player"]!=1 || counts["pickup"]!=166 ||
        counts["spawn"]!=32 || counts["flying"]!=9 || counts["prop"]!=50 ||
        counts["button"]!=6 || counts["switch"]!=3 ||
        counts["BP_ExplosiveBarrel"]!=5 || counts["BP_ExplosiveBarrel2"]!=5)
        throw std::runtime_error("Unexpected Horde placement counts");
    std::cout<<geometry.size()<<" structural proxies support all player, spawn and pickup positions\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
