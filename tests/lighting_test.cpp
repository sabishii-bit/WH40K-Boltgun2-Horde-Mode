#include "lighting.hpp"
#include "shafts.hpp"
#include "bounce.hpp"
#include "pak.hpp"

#include <charconv>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace {
void expect(std::string_view data, std::string_view token, size_t expected) {
    size_t count=0;
    for (size_t i=0; (i=data.find(token,i))!=data.npos; i+=token.size()) ++count;
    if (count!=expected)
        throw std::runtime_error("Unexpected light field "+std::string(token)+" count "+std::to_string(count));
}

void bounds(std::string_view row, std::string_view token, float lo, float hi) {
    const auto pos=row.find(token);
    if (pos==row.npos) throw std::runtime_error("Missing light field "+std::string(token));
    float value=0;
    const auto result=std::from_chars(row.data()+pos+token.size(), row.data()+row.size(),value);
    if (result.ec!=std::errc() || !(value>=lo && value<=hi))
        throw std::runtime_error("Invalid light field "+std::string(token));
}
}

int main(int argc,char** argv) try {
    if (argc!=2) return 2;
    const bg::Pak pak(argv[1]);
    const auto objects=bg::placements(pak);
    std::ostringstream shafts,bounce;
    bg::write_shafts(shafts,pak,objects);
    bg::write_bounce(bounce,pak,objects);
    const auto fill=bounce.str();
    expect(fill,"{x=",49);
    expect(fill,"nan",0);
    expect(fill,"inf",0);
    const auto beams=shafts.str();
    expect(beams,"SM_GodRaySquare",1);
    expect(beams,"SM_GodRayMultiRay",1);
    expect(beams,"['ScrollSpeed']",2);
    expect(beams,"['Depth Fade Distance']",1);
    expect(beams,"color={R=",2);
    expect(beams,"},\n",13); // Eleven authored transforms and two material groups.
    std::ostringstream out;
    bg::write_lighting(out,pak);
    const auto data=out.str();
    const std::string_view lua=data;
    expect(lua,"arena.post={",1);
    expect(lua,"BloomIntensity=1.15,",1);
    expect(lua,"AmbientOcclusionPower=4,",1);
    expect(lua,"AmbientCubemapIntensity=1,",1);
    bounds(lua,"tint={R=",.5404f,.5406f);
    expect(lua,"arena.lights={",1);
    expect(lua,"'BP_Candle',",624);
    expect(lua,"'BP_SkullPileCandles_A',",15);
    expect(lua,"'BP_SkullPileCandles_B',",8);
    expect(lua,"'Hanging',",27);
    expect(lua,",fire=",27);
    expect(lua,"arena.barrier={",1);
    expect(lua,",barrier=true",1);
    expect(lua,"arena.accents={",1);
    const auto split=lua.find("arena.accents");
    const auto primary=lua.substr(0,split);
    const auto accents=lua.substr(split);
    expect(primary,"kind='point'",9);
    expect(primary,"kind='rect'",12);
    expect(primary,"kind='spot'",19);
    expect(primary,"units=1,",27);
    expect(primary,"shadow=true",12);
    expect(primary,"temperature=1700,",4);
    // Two components per chandelier. Validate the blueprint-relative offsets,
    // actor scale, opposing rotations and a placed intensity override.
    expect(primary,",width=800,height=800,",12);
    expect(primary,",intensity=300000,radius=3000,",1);
    int up=0,down=0;
    std::istringstream lines(data);
    for (std::string row;std::getline(lines,row);) {
        if (!row.starts_with("{kind=")) continue;
        bounds(row,",x=",2800,22000);
        bounds(row,",y=",-10000,6000);
        bounds(row,",z=",0,5700);
        bounds(row,",radius=",1,6500);
        bounds(row,",intensity=",1,350000);
        if (row.starts_with("{kind='rect'")) {
            expect(row,",shadow=true,",1);
            if (row.find(",pitch=-")!=row.npos) {
                ++down;
                bounds(row,",pitch=",-90.01f,-89.99f);
            } else {
                ++up;
                bounds(row,",pitch=",89.99f,90.01f);
            }
            if (row.find(",intensity=300000,")!=row.npos) {
                bounds(row,",x=",15840.6f,15840.8f);
                bounds(row,",z=",2344.1f,2344.3f);
            }
        } else if (row.starts_with("{kind='spot'")) {
            // The window's cooked FColor has blue in byte 0, red in byte 2.
            bounds(row,",r=",.651f,.652f);
            bounds(row,",g=",.361f,.362f);
            expect(row,",b=1,units=1,",1);
            expect(row,",shadow=false,",1);
        }
    }
    if (up!=6 || down!=6) throw std::runtime_error("Chandelier orientations changed");
    expect(accents,"kind='point'",619);
    expect(accents,"pattern=patterns[",614);
    expect(accents,",rate=0.2",37);
    expect(accents,"radius=0,",0);
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
