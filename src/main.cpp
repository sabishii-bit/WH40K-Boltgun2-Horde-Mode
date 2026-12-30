#include "horde.hpp"
#include "encounters.hpp"
#include "scripts.hpp"
#include "geometry.hpp"
#include "lighting.hpp"
#include "shafts.hpp"
#include "bounce.hpp"
#include "navigation.hpp"
#include "stream.hpp"
#include "config_paths.hpp"
#include "steam_paths.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <set>
#include <map>
#include <algorithm>
#include <iomanip>
#include <cmath>

namespace {
void arena(std::ostream& out,const std::vector<bg::Placement>& objects,
           const std::vector<bg::Placement>& blocks, const bg::IoStore& io) {
    std::set<std::string> files;
    for (const auto& c:io.files()) files.insert(c.path);
    const std::map<std::string,std::string> props={
        {"BP_ExplosiveBarrel","BP_ExplosiveBarrel_A"},{"BP_ExplosiveBarrel2","BP_ExplosiveBarrel_B"},
        {"BP_EnergyPylon_Red","BP_Pylon_B"},{"BP_EnergyPylon_Orange","BP_Pylon_B"},
        {"BP_EnergyPylon_Purple","BP_Pylon_C"},{"BP_Brazier","BP_Brazier_A"},
        {"BP_BrazierBarrel","BP_BrazierBarrel_A"},{"BP_ServoScrap","BP_Scrap_D"},
        {"BP_PropCables","BP_Scrap_B"},{"BP_PropCasings","BP_Scrap_C"}};
    const std::set<std::string> bosses={"BP_EncounterSpawnPoint12","BP_EncounterSpawnPoint13",
        "BP_EncounterSpawnPoint18","BP_EncounterSpawnPoint20"};
    out<<std::setprecision(8)<<"local arena={spawns={},flying={},boss={},pickups={},props={},buttons={},switches={},chains={}}\n";
    for (const auto& p:blocks) {
        for (auto v:{p.x,p.y,p.z,p.pitch,p.yaw,p.roll,p.sx,p.sy,p.sz})
            if (!std::isfinite(v)) throw std::runtime_error("Nonfinite arena geometry");
    }
    unsigned players=0,spawns=0,bossPoints=0,barrels=0;
    for (const auto& p:objects) {
        if (p.kind=="player") {
            out<<"arena.start=";
            ++players;
        } else if (p.kind=="spawn") {
            const auto key=p.name.find("Flying")!=std::string::npos?"flying":"spawns";
            if (p.name=="BP_EncounterSpawnPoint_AMBULL") out<<"arena.ambull=";
            else out<<"arena."<<key<<"[#arena."<<key<<"+1]=";
            ++spawns;
        } else if (p.kind=="chain") {
            out<<"arena.chains[#arena.chains+1]={"<<p.x<<","<<p.y<<","<<p.z<<","
               <<p.end[0]<<","<<p.end[1]<<","<<p.end[2]<<","<<p.sx<<"}\n";
            continue;
        } else if (p.kind=="prop") {
            const auto& name=props.at(p.name);
            if (!files.contains("Boltgun2/Content/SA/Art/Environments/SpriteProps/BPs/"+name+".uasset"))
                throw std::runtime_error("Missing sequel prop "+name);
            if (name.starts_with("BP_ExplosiveBarrel")) ++barrels;
            out<<"arena.props[#arena.props+1]=";
        } else if (p.kind=="button" || p.kind=="switch") {
            if (p.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos)
                throw std::runtime_error("Bad trigger name");
            const auto key=p.kind=="button"?"buttons":"switches";
            out<<"arena."<<key<<"[#arena."<<key<<"+1]=";
        } else if (p.kind=="pickup") {
            if (p.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos)
                throw std::runtime_error("Bad pickup name");
            if (p.name.starts_with("BP_WeaponPickup_")) {
                if (p.name!="BP_WeaponPickup_Boltgun") continue;
                out<<"arena.podium=";
            } else {
                if (p.name.starts_with("BP_KeyPickup") || p.name=="BP_RelicPickup_MunitionsBoon") continue;
                if (!files.contains("Boltgun2/Content/SA/Blueprints/Pickups/"+p.name+".uasset")) continue;
                out<<"arena.pickups[#arena.pickups+1]=";
            }
        } else continue;
        out<<"{"<<p.x<<","<<p.y<<","<<p.z<<","<<p.yaw;
        if (p.kind=="pickup") out<<",'"<<p.name<<"'";
        if (p.kind=="prop" || p.kind=="button" || p.kind=="switch")
            out<<",'"<<(p.kind=="prop" ? props.at(p.name) : p.name)<<"',"
               <<p.pitch<<","<<p.roll<<","<<p.sx<<","<<p.sy<<","<<p.sz;
        if (p.kind=="prop") out<<",owner="<<p.owner;
        out<<"}\n";
        if (bosses.contains(p.name)) {
            ++bossPoints;
            out<<"arena.boss[#arena.boss+1]=arena.spawns[#arena.spawns]\n";
        }
    }
    if (players!=1 || spawns!=32 || bossPoints!=4 || barrels!=10 || blocks.empty())
        throw std::runtime_error("Unsupported arena");
}
}

namespace fs=std::filesystem;
int wmain(int argc,wchar_t** argv) try {
    const std::wstring_view mode=argc>1 ? argv[1] : L"";
    if (argc==2 && mode==L"--scene") return bg::stream_arena();
    if (argc==2 && mode==L"--card") return bg::stream_arena("card");
    if (argc==3 && (mode==L"--pipe-scene" || mode==L"--pipe-card" || mode==L"--pipe-effects")) {
        const auto pid=std::stoul(argv[2]);
        if (!pid) throw std::runtime_error("Invalid client");
        return bg::stream_arena(mode==L"--pipe-scene" ? "scene" : mode==L"--pipe-card" ? "card" : "effects",pid);
    }
    fs::path source, target, output, runtime="runtime/main.lua";
    for (int i=1;i<argc;i++) {
        const std::wstring_view arg=argv[i];
        if (arg==L"--help") {
            std::cout<<"BoltgunMount [--source DIR] [--target DIR] [--output DIR] [--runtime FILE]\n";
            return 0;
        }
        if (++i==argc) throw std::runtime_error("Missing value for "+bg::utf8Path(arg));
        if (arg==L"--source") source=argv[i];
        else if (arg==L"--target") target=argv[i];
        else if (arg==L"--runtime") runtime=argv[i];
        else if (arg==L"--output") output=argv[i];
        else throw std::runtime_error("Unknown option "+bg::utf8Path(arg));
    }
    if (source.empty() || target.empty()) {
        const auto steam=bg::findSteamGames();
        auto single=[](const auto& matches,const std::string& game,const std::string& flag) {
            if (matches.size()!=1)
                throw std::runtime_error((matches.empty() ? "Steam did not find " : "Steam found multiple copies of ")
                    +game+". Specify its game folder with "+flag+" DIR.");
            return matches.front();
        };
        if (source.empty()) source=single(steam.sources,"Boltgun","--source");
        if (target.empty()) target=single(steam.targets,"Boltgun 2","--target");
    }
    bg::Pak pak(source/"Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak");
    const auto root=target/"Boltgun2/Content/Paks";
    bg::IoStore io(root/"Boltgun2-Windows.utoc");
    bg::Scripts scripts(root/"global.ucas");
    std::cout<<"PAK v"<<pak.version()<<" ("<<pak.files().size()<<" files), IoStore ("
             <<io.files().size()<<" files), "<<scripts.names().size()<<" script objects\n";
    for (auto name:{"BGEnemySpawnerBase.SpawnEnemy","BGEnemySpawnerBase.GetMostRecentlySpawnedEnemy",
                    "BGCharacter.IsDead","BGNonPlayableCharacterBase.ForceAwareness"}) {
        if (!scripts.contains(std::string("/Script/Boltgun.")+name))
            throw std::runtime_error(std::string("Missing gameplay function ")+name);
    }
    auto game=bg::load_horde(pak);
    std::ostringstream data;
    bg::write_lua(data,game,io);
    size_t waves=0;
    std::set<std::string> types;
    for (auto& round:game.rounds) {
        waves+=round.waves.size();
        for (auto& w:round.waves) for (auto& e:w.enemies) types.insert(e.type);
    }
    std::cout<<game.rounds.size()<<" rounds, "<<waves<<" waves including bosses, "<<types.size()<<" enemy types\n";
    auto objects=bg::placements(pak);
    auto blocks=bg::boxes(pak,objects);
    arena(data,objects,blocks,io);
    bg::write_lighting(data,pak);
    bg::write_shafts(data,pak,objects);
    bg::write_bounce(data,pak,objects);
    bg::write_encounters(data,pak);
    bg::write_navigation(data,blocks,pak,objects);
    std::cout<<objects.size()<<" source placements, "<<blocks.size()<<" structural proxies\n";
    if (output.empty()) return 0;
    std::ifstream script(runtime,std::ios::binary);
    if (!script) throw std::runtime_error("Cannot open runtime "+bg::utf8Path(runtime));
    data<<script.rdbuf();
    if (!data) throw std::runtime_error("Cannot read mod runtime");
    auto dest=output/"BoltgunHorde/Scripts/main.lua";
    fs::create_directories(dest.parent_path());
    auto helper=dest.parent_path().parent_path()/"BoltgunMount.exe";
    fs::copy_file(fs::absolute(argv[0]),helper,fs::copy_options::overwrite_existing);
    fs::copy_file(fs::absolute(argv[0]).parent_path()/"HordeReader.dll",
                  helper.parent_path()/"HordeReader.dll",fs::copy_options::overwrite_existing);
    std::ofstream config(helper.parent_path()/"source.ini");
    config<<bg::utf8Path(fs::absolute(source/"Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak"))<<"\n";
    config.close();
    if (!config) throw std::runtime_error("Could not write source configuration");
    std::ofstream file(dest,std::ios::binary);
    file<<data.str();
    file.close();
    if (!file) throw std::runtime_error("Failed writing mod");
    std::cout<<"Built "<<std::quoted(bg::utf8Path(dest))<<"\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"BoltgunMount: "<<e.what()<<"\n";
    return 1;
}
