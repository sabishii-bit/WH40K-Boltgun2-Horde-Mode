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
        const auto air=lua.find("arena.flyingTeleports={");
        const auto encounters=lua.find("arena.encounters={");
        if (!lua.starts_with("arena.teleports={") || air>=encounters || encounters==lua.npos)
            throw std::runtime_error("Missing Horde teleport zones");
        const auto ground=lua.substr(0,air),flying=lua.substr(air,encounters-air);
        expect(ground,",radius=200,capacity=2}",22);
        expect(flying,",radius=200,capacity=2}",10);
        expect(lua,",radius=",32);
        expect(ground,"{6840,-5720,960,",1);
        expect(ground,"{13160,-1950,2080,",1);
        expect(ground,"{8320,-960,0,",1);
        expect(ground,"{6680,960,",0);
        expect(flying,"{6680,960,1371,",1); // Flight plane above the 1120 cm root.
        expect(lua,"{5280,-1000,",0); // BP_ArenaZone inherits the unsafe default.
        expect(lua,"arena.encounters={",1);
        expect(lua,"{box={",10);
        expect(lua,"exit=true",1);
        const auto split=lua.find("{box={17250,-2230,2460,32,424,536},exit=true,chance=1");
        if (split==lua.npos) throw std::runtime_error("Missing exit trigger");
        const auto loot=lua.find("arena.deathLoot={");
        if (loot==lua.npos || loot<=split) throw std::runtime_error("Missing Horde death pickups");
        const auto guards=lua.substr(0,split),exitGroup=lua.substr(split,loot-split);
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
        const auto timing=lua.find("arena.attackTiming={");
        if (timing==lua.npos || timing<=loot) throw std::runtime_error("Missing enemy attack timings");
        const auto pools=lua.substr(loot,timing-loot);
        expect(pools,"={chance=",17);
        expect(pools,"={chance=0.04,",9);
        expect(pools,"={chance=0.05,",8);
        expect(pools,"HeavyStubberCultist={chance=0.04,'BP_BoltgunSpecialAmmoPickup_Kraken_Mini'",1);
        expect(pools,"PlasmaGunCultist={chance=0.04,'BP_BoltgunSpecialAmmoPickup_Kraken_Mini'",1);
        expect(pools,"AmbullNoBurrow={chance=0.05,'BP_BoltgunSpecialAmmoPickup_Kraken_Mini',"
                     "'BP_BoltgunSpecialAmmoPickup_Dragonfire_Mini','BP_BoltgunSpecialAmmoPickup_Vengeance_Mini'",1);
        expect(pools,"ChosenChampion={chance=0.05,'BP_BoltgunSpecialAmmoPickup_Kraken_Mini',"
                     "'BP_RelicPickup_HammerOfWrath_Mini','BP_RelicPickup_InfinteAmmo_Mini',"
                     "'BP_RelicPickup_AuraOfDoom_Mini','BP_RelicPickup_AuraOfDoom_Mini'}",1);
        expect(pools,"'BP_RelicPickup_HammerOfWrath_Mini'",17);
        expect(pools,"'BP_RelicPickup_InfinteAmmo_Mini'",17);
        expect(pools,"'BP_RelicPickup_AuraOfDoom_Mini'",18);
        expect(pools,"_Mini'",71);
        const auto attacks=lua.substr(timing);
        expect(attacks,"={base={",20);
        expect(attacks,"easy={",4);
        expect(attacks,"extreme={",4);
        expect(attacks,"['",70);
        expect(attacks,"]=false",3);
        expect(attacks,"Terminator={base={['Power Fist']=1,['Reaper Autocannon']=4,['Teleport']=30,},"
                       "easy={['Power Fist']=2,['Reaper Autocannon']=6,['Teleport']=false,},",1);
        expect(attacks,"\nFlamer={base={['Flickering Flames']=2,},},",1);
        expect(attacks,"ExaltedFlamer={base={['Flickering Flames']=2,['Blue Fire']=3,},"
                       "easy={['Flickering Flames']=3,['Blue Fire']=false,},",1);
        expect(attacks,"GreatUncleanOne={base={['Bilesword Sweep']=2,['Puke Bile']=5,"
                       "['Nurglings Crawl Forth']=10,['Doomsday Bell Toll']=10,},"
                       "extreme={['Bilesword Sweep']=4,['Puke Bile']=6,"
                       "['Nurglings Crawl Forth']=6,['Doomsday Bell Toll']=false,},",1);
        expect(attacks,"LordOfChange={base={['Baleful Sword']=4,",1);
        expect(attacks,"['Fly To Position']=45",1);
        expect(attacks,"['Fly To Position']=30",2);
        expect(attacks,"Nurgling={base={['Claw Attack W/ Jump']=0.4,['Claw Attack Close']=1,['Slop Attack']=15,},},",1);
        expect(attacks,"Sorcerer=",0);
        expect(attacks,"AutogunCultist={base={['Ranged Attack']=3,['Weapon Jam']=5,},},",1);
        expect(attacks,"TacticalMarine={base={['Ranged']=3,['Knife']=2,},"
                       "easy={['Ranged']=2.5,['Grenade']=35,},"
                       "extreme={['Ranged']=1,['Knife']=0.5,['Grenade']=10,},},",1);
        expect(attacks,"ChosenChampion={base={['PlasmaGun']=4,['Melee']=2,['MeleeWChase']=2,},},",1);
        expect(attacks,"BloatDrone={base={['Spitter Attack']=6,",1);
        expect(attacks,"Screamer={base={['Lamprey Bite']=1.5,",1);
        expect(attacks,"BlueHorror={base={['Claw']=1.5,['ClawChase']=1.5,",1);
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
