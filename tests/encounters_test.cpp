#include "encounters.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>

static void expect(std::string_view data,std::string_view token,size_t wanted) {
    size_t found=0;
    for (auto p=data.find(token);p!=data.npos;p=data.find(token,p+token.size())) ++found;
    if (found!=wanted) throw std::runtime_error("Unexpected count for "+std::string(token)+": "+std::to_string(found));
}

int main(int argc,char** argv) {
    if (argc!=2) {
        std::cerr<<"usage: encounters_test <Boltgun.pak>\n";
        return 2;
    }
    try {
        const bg::Pak pak(argv[1]);
        std::ostringstream out;
        bg::write_encounters(out,pak);
        const std::string data=out.str();
        const std::string_view lua=data;
        expect(lua,"arena.encounters={",1);
        expect(lua,"{box={",10);
        expect(lua,"exit=true",1);
        const auto split=lua.find("{box={17250,-2230,2460,32,424,536},exit=true,chance=1");
        if (split==lua.npos) throw std::runtime_error("Missing exit trigger");
        const auto guards=lua.substr(0,split),exitGroup=lua.substr(split);
        expect(guards,",640,640,320},chance=0.4,corpse={",9);
        expect(guards,"'BP_Corpse_A'",5);
        expect(guards,"'BP_Corpse_B'",4);
        expect(guards,"'Boltgun.Faction.Tzeentch.BlueHorror'",5);
        expect(guards,"'Boltgun.Faction.Nurgle.Nurgling'",4);
        expect(guards,"minimum=0",9);
        expect(guards,"{box={6474,2837,1280,640,640,320},chance=0.4,corpse={6474,2837,960,",1);
        expect(guards,"'Boltgun.Faction.Tzeentch.BlueHorror',point={6474,2837,960,",1);
        expect(exitGroup,"corpse=",0);
        expect(exitGroup,"'Boltgun.Faction.Nurgle.Nurgling'",18);
        expect(exitGroup,",1920,",18);
        expect(exitGroup,"minimum=0",0);
        expect(exitGroup,"minimum=1",11);
        expect(exitGroup,"minimum=2",7);
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
