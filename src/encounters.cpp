#include "encounters.hpp"
#include "package.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string_view>

namespace bg {
namespace {
using Fields = std::vector<Prop>;
using Vec = std::array<float,3>;

void require(bool valid) {
    if (!valid) throw std::runtime_error("Unsupported Horde encounter data");
}

Bytes field(const Fields& fields,std::string_view name) {
    for (const auto& f:fields) if (f.name==name) return f.data;
    return {};
}

Vec vector3(Bytes data,Vec fallback={}) {
    if (data.empty()) return fallback;
    Vec v{read<float>(data),read<float>(data,4),read<float>(data,8)};
    for (float n:v) require(std::abs(n)<1e6f);
    return v;
}

struct Point {
    Vec pos;
    float yaw;
};

Point point(const Package& map,int32_t actor) {
    const auto root=read<int32_t>(field(map.properties(actor),"RootComponent"));
    const auto fields=map.properties(root);
    require(field(fields,"AttachParent").empty() && !field(fields,"RelativeLocation").empty());
    return {vector3(field(fields,"RelativeLocation")),vector3(field(fields,"RelativeRotation"))[1]};
}

std::string attack_name(Bytes bytes) {
    // UE4 FStrings include a terminator. Negative counts denote UTF-16,
    // used here by Reaper Autocannon and Bilesword Sweep for a final NBSP.
    const auto n=read<int32_t>(bytes);
    require(n!=0 && n>=-256 && n<=256);
    const auto length=static_cast<size_t>(std::abs(n));
    require(bytes.size()==4+length*(n<0?2:1));
    std::string name;
    for (size_t i=0;i<length;++i) {
        const auto c=n<0?read<uint16_t>(bytes,4+2*i):bytes[4+i];
        if (i+1==length) require(c==0);
        else {
            require(c<128 || c==0xa0);
            name.push_back(static_cast<char>(c));
        }
    }
    const auto end=name.find_last_not_of(" \t\r\n\v\f\xa0");
    require(end!=name.npos);
    name.resize(end+1);
    require(name.find_first_not_of(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==name.npos);
    return name;
}

void attack_timing(std::ostream& out,const Pak& pak,const std::string& path,
                   const std::string& source,const std::string& tag) {
    // Older pawns store durations as fields instead of attack arrays. Match
    // them by the names reported by the sequel's live attack components.
    // Some UE5 attacks split a single UE4 move into two range variants.
    struct Timer { std::string_view enemy,attack,field; };
    static constexpr Timer timers[]={
        {"AutogunCultist","Ranged Attack","RangedAttack_CooldownPeriod"},
        {"AutogunCultist","Weapon Jam","WeaponJamCoolDownDuration"},
        {"PlasmagunCultist","Plasma Shot","PlasmaGunCooldownDuration"},
        {"StubberCultist","Ranged Attack","StubberCooldownDuration"},
        {"StubberCultist","Ranged Attack Lond Range","StubberCooldownDuration"},
        {"CultistSergeant","Shotgun","ShotgunCooldownDuration"},
        {"TacticalMarine","Ranged","RangedAttack_CooldownPeriod"},
        {"TacticalMarine","Knife","Melee_CooldownPeriod"},
        {"TacticalMarine","Grenade","Grenade_CooldownPeriod"},
        {"AspiringChampion","PlasmaGun","RangedAttack_CooldownPeriod"},
        {"AspiringChampion","Melee","Melee_CooldownPeriod"},
        {"AspiringChampion","Chase","Melee_CooldownPeriod"},
        {"ChosenChampion","PlasmaGun","RangedAttack_CooldownPeriod"},
        {"ChosenChampion","Melee","Melee_CooldownPeriod"},
        {"ChosenChampion","MeleeWChase","Melee_CooldownPeriod"},
        {"PlagueToad","Bile Barrage","Bile_CooldownPeriod"},
        {"PlagueToad","Tongue Jab","TongueJab_CoolDownPeriod"},
        {"LesserPlagueToad","Bile Barrage","Bile_CooldownPeriod"},
        {"LesserPlagueToad","Tongue Jab","TongueJab_CoolDownPeriod"},
        {"Nurgling","Claw Attack W/ Jump","ChaseLeap_Cooldown"},
        {"Nurgling","Claw Attack Close","Claw_CooldownDuration"},
        {"Nurgling","Slop Attack","Slop_CooldownPeriod"},
        {"BloatDrone","Spitter Attack","PlagueSpitter_CoolDownPeriod"},
        {"PinkHorror","Fireball","CooldownPeriod"},
        {"BlueHorror","Claw","Melee_CooldownPeriod"},
        {"BlueHorror","ClawChase","Melee_CooldownPeriod"},
        {"Screamer","Lamprey Bite","Melee_CooldownPeriod"},
        {"Ambull","Melee","MeleeCooldownDuration"},
        {"Ambull","MeleeChase","MeleeCooldownDuration"}
    };
    auto attack=[&](std::string_view name,Bytes seconds,bool enabled=true) {
        const auto cooldown=read<float>(seconds);
        require(std::isfinite(cooldown) && cooldown>=0);
        out<<"['"<<name<<"']=";
        if (enabled) out<<cooldown;
        else out<<"false";
        out<<",";
    };
    auto config=[&](const std::string& suffix,const char* difficulty) {
        // The Chosen Champion inherits the standard Aspiring Champion
        // attack timers. The Extreme override only applies to the latter.
        if (source=="ChosenChampion" && !suffix.empty()) return false;
        const auto stem="BP_"+(source=="ChosenChampion"?"AspiringChampion":source)+"_SpecificData"+suffix;
        // Only the Aspiring Champion file uses a lower-case "extreme".
        // Its class export still spells the suffix with a capital E.
        auto file=path+stem+".uasset";
        if (source=="AspiringChampion" && suffix=="_Child_Extreme" && !pak.find(file))
            file=path+"BP_AspiringChampion_SpecificData_Child_extreme.uasset";
        if (!pak.find(file)) return false;
        const Package data(pak,file);
        const auto defaults=data.properties(data.find("Default__"+stem+"_C"));
        const auto array=field(defaults,"AttackDataConfig");
        if (array.empty()) {
            bool found=false;
            for (const auto& timer:timers) {
                if (timer.enemy!=source) continue;
                const auto seconds=field(defaults,timer.field);
                if (seconds.empty()) continue;
                if (!found) {
                    if (suffix.empty()) out<<tag<<"={";
                    out<<difficulty<<"={";
                    found=true;
                }
                attack(timer.attack,seconds);
            }
            if (found) out<<"},";
            return found;
        }
        const auto count=read<uint32_t>(array);
        require(array.size()>=53 && count>0 && count<=128 &&
                data.fname(array.subspan(12))=="StructProperty" &&
                read<uint32_t>(array,20)==array.size()-53 &&
                data.fname(array.subspan(28))=="BGEnemyAttackDataConfig" && !array[52]);
        if (suffix.empty()) out<<tag<<"={";
        out<<difficulty<<"={";
        size_t at=53;
        for (uint32_t i=0;i<count;++i) {
            const auto row=data.tags(array,at);
            const auto enabled=std::ranges::find(row,"bIsEnabled",&Prop::name);
            require(enabled!=row.end() && enabled->type=="BoolProperty" &&
                    data.fname(field(row,"DifficultyLevel"))=="EDifficultyLevel::Easy");
            attack(attack_name(field(row,"AttackName")),field(row,"CooldownTime"),enabled->inner=="true");
        }
        require(at==array.size());
        out<<"},";
        return true;
    };
    if (!config("","base")) return;
    config("_Child_Easy","easy");
    config("_Child_Extreme","extreme");
    out<<"},\n";
}

void enemy_data(std::ostream& out,const Pak& pak) {
    // Only these miniature pickups have matching classes in Boltgun 2's
    // /Game/SA/Blueprints/Pickups folder. Keep the cooked spelling.
    static constexpr std::string_view supported[]={
        "BP_BoltgunSpecialAmmoPickup_Kraken_Mini","BP_BoltgunSpecialAmmoPickup_Dragonfire_Mini",
        "BP_BoltgunSpecialAmmoPickup_Vengeance_Mini","BP_RelicPickup_HammerOfWrath_Mini",
        "BP_RelicPickup_InfinteAmmo_Mini","BP_RelicPickup_AuraOfDoom_Mini"
    };
    std::ostringstream timing;
    timing<<std::setprecision(7)<<"arena.attackTiming={\n";
    out<<std::setprecision(7)<<"arena.deathLoot={\n";
    auto write=[&](const std::string& name,std::string folder="",float inherited=0.f) {
        if (folder.empty()) folder=name;
        const auto path="Boltgun/Content/Data/Enemies/"+folder+"/";
        auto tag=name;
        if (name=="PlasmagunCultist") tag="PlasmaGunCultist";
        if (name=="StubberCultist") tag="HeavyStubberCultist";
        if (name=="Ambull") tag="AmbullNoBurrow";
        attack_timing(timing,pak,path,name,tag);
        const auto stem="BP_"+name+"_CoreData";
        const Package data(pak,path+stem+".uasset");
        const auto defaults=data.properties(data.find("Default__"+stem+"_C"));
        const auto horde=field(defaults,"HordeDeathPickups");
        if (horde.empty()) return 0.f;
        size_t at=0;
        const auto fields=data.tags(horde,at);
        const auto chance=field(fields,"DropChance");
        const auto rate=chance.empty()?inherited:read<float>(chance);
        const auto classes=field(fields,"PickupClasses");
        const auto count=read<uint32_t>(classes);
        require(at==horde.size() && rate>0 && rate<=1 && count>0 && classes.size()==4+4ull*count);
        out<<tag<<"={chance="<<rate;
        // Entries are selected by index. Duplicates give a pickup more weight.
        for (size_t i=0;i<count;++i) {
            const auto id=read<int32_t>(classes,4+4*i);
            auto pickup=data.object(id);
            require(id<0 && pickup.ends_with("_C"));
            pickup.resize(pickup.size()-2);
            require(std::ranges::find(supported,pickup)!=std::end(supported) &&
                    data.object(data.outer(id))=="/Game/Blueprints/Pickups/"+pickup);
            out<<",'"<<pickup<<"'";
        }
        out<<"},\n";
        return rate;
    };
    // The Chosen Champion overrides the array but inherits DropChance.
    const auto champion=write("AspiringChampion");
    write("ChosenChampion","AspiringChampion",champion);
    for (auto name:{"AutogunCultist","PlasmagunCultist","StubberCultist","CultistSergeant",
                   "TacticalMarine","Terminator","Ambull"})
        write(name);
    for (auto name:{"BloatDrone","LesserPlagueToad","PlagueToad","Nurgling","GreatUncleanOne"})
        write(name,std::string("NurgleDaemons/")+name);
    for (auto name:{"BlueHorror","PinkHorror","Flamer","ExaltedFlamer","Screamer","LordOfChange"})
        write(name,std::string("TzeentchDaemons/")+name);
    out<<"}\n"<<timing.str()<<"}\n";
}

void teleport_zone(std::ostream& ground,std::ostream& air,const Package& map,int32_t actor) {
    const auto fields=map.properties(actor);
    // BP_ArenaZone defaults to unsafe. Only map instances that opt in may
    // receive teleports, and FlyingOnly volumes must never receive walkers.
    if (!std::any_of(fields.begin(),fields.end(),[](const Prop& f) {
        return f.name=="bIsSafeForTeleport" && f.type=="BoolProperty" && f.inner=="true";
    })) return;
    const auto movement=field(fields,"ZoneMovementType");
    const bool flying=!movement.empty();
    require(!flying || map.fname(movement)=="EZoneMovementType::FlyingOnly");
    require(read<int32_t>(field(fields,"RootComponent"))==read<int32_t>(field(fields,"RadiusVolume")));
    const auto capacity=read<int32_t>(field(fields,"ZoneCapacityMax"));
    require(capacity>0);
    auto center=point(map,actor).pos;

    // The level bakes five world-space FVector traces around the query
    // circle. Ground traces follow the floor, while flight traces all lie
    // on the same plane above the volume origin.
    const auto traces=field(fields,"TracePoints");
    require(traces.size()==53+5*12 && read<uint32_t>(traces)==5 &&
            map.fname(traces.subspan(12))=="StructProperty" && read<uint32_t>(traces,20)==5*12 &&
            map.fname(traces.subspan(28))=="Vector" && !traces[52]);
    float radius=0;
    for (size_t at=53;at<traces.size();at+=12) {
        const auto p=vector3(traces.subspan(at,12));
        const auto r=std::hypot(p[0]-center[0],p[1]-center[1]);
        if (at==53) {
            radius=std::round(r);
            if (flying) center[2]=p[2];
        }
        require(radius>0 && std::abs(r-radius)<.01f);
        require(!flying || std::abs(p[2]-center[2])<.01f);
    }
    (flying?air:ground)<<"{"<<center[0]<<","<<center[1]<<","<<center[2]
                       <<",radius="<<radius<<",capacity="<<capacity<<"},\n";
}

void box(std::ostream& out,const Package& map,int32_t trigger) {
    const auto fields=map.properties(trigger);
    const auto root=read<int32_t>(field(fields,"PlayerTriggerArea"));
    require(root==read<int32_t>(field(fields,"RootComponent")) && map.type(root)=="BoxComponent");
    const auto shape=map.properties(root);
    require(vector3(field(shape,"RelativeRotation"))==Vec{});
    const auto scale=vector3(field(shape,"RelativeScale3D"),{1,1,1});
    // The PlayerDetection template inherits UBoxComponent's default half-size.
    const auto extent=vector3(field(shape,"BoxExtent"),{32,32,32});
    out<<"{box={";
    for (float n:point(map,trigger).pos) out<<n<<",";
    for (size_t i=0;i<3;++i) {
        require(extent[i]>0 && scale[i]>0);
        out<<(i?",":"")<<extent[i]*scale[i];
    }
    out<<"},";
}

void enemy(std::ostream& out,const Package& map,int32_t actor) {
    require(map.type(actor)=="BPEnemySpawner_C");
    const auto fields=map.properties(actor);
    const auto kind=map.fname(field(fields,"EnemySelection"));
    const auto minimum=field(fields,"MinDifficulty");
    const auto level=minimum.empty()?"EDifficultyLevel::Easy":map.fname(minimum);
    require(kind=="EBGEnemyType::BlueHorror" || kind=="EBGEnemyType::Nurgling");
    require(level=="EDifficultyLevel::Easy" || level=="EDifficultyLevel::Medium" || level=="EDifficultyLevel::Hard");
    const auto p=point(map,actor);
    out<<"{tag='Boltgun.Faction."<<(kind=="EBGEnemyType::BlueHorror"?"Tzeentch.BlueHorror":"Nurgle.Nurgling")
       <<"',point={"<<p.pos[0]<<","<<p.pos[1]<<","<<p.pos[2]<<","<<p.yaw<<"},minimum="
       <<(level=="EDifficultyLevel::Medium"?1:level=="EDifficultyLevel::Hard"?2:0)<<"},";
}

// Decode only the two call forms in the level script. FFieldPaths reference
// properties on Default__Horde_1_C, not the map's actor export numbers.
struct Calls {
    float chance{};
    std::vector<std::pair<int32_t,int32_t>> summons;
    std::vector<int32_t> exit;
};

Calls calls(const Package& map) {
    const auto graph=map.serial(map.find("ExecuteUbergraph_Horde_1"));
    const auto owner=map.find("Horde_1_C");
    const auto defaults=map.properties(map.find("Default__Horde_1_C"));
    auto instance=[&](Bytes expr) {
        require(expr[0]==1 && read<uint32_t>(expr,1)==1 && read<int32_t>(expr,13)==owner);
        return read<int32_t>(field(defaults,map.fname(expr.subspan(5))));
    };
    Calls result;
    for (size_t i=0;i<graph.size();++i) {
        const auto b=graph.subspan(i);
        // EX_LocalVirtualFunction "Summon Daemon" (guard, spawner), return.
        if (b.size()>=45 && b[0]==0x45 && b[9]==1 && b[26]==1 && b[43]==0x16 && b[44]==0x4d &&
            map.fname(b.subspan(1))=="Summon Daemon") {
            result.summons.emplace_back(instance(b.subspan(9)),instance(b.subspan(26)));
        }
        // EX_CallMath RandomBoolWithWeight(EX_FloatConst).
        if (b.size()>=11 && b[0]==0x68 && b[5]==0x1e && b[10]==0x16 &&
            map.object(read<int32_t>(b,1))=="RandomBoolWithWeight") {
            require(result.chance==0);
            result.chance=read<float>(b,6);
        }
        // EX_Context spawner.EX_FinalFunction SpawnEnemy(). The two initial
        // cultists are a separate pair of calls before the exit sequence.
        if (b.size()>=36 && b[0]==0x19 && b[1]==1 && read<uint32_t>(b,2)==1 &&
            b[30]==0x1c && b[35]==0x16 && map.object(read<int32_t>(b,31))=="SpawnEnemy") {
            const auto actor=instance(b.subspan(1));
            if (map.fname(field(map.properties(actor),"EnemySelection"))!="EBGEnemyType::AutogunCultist")
                result.exit.push_back(actor);
        }
    }
    require(result.summons.size()==9 && result.exit.size()==18 && result.chance>0 && result.chance<=1);
    return result;
}
} // namespace

void write_encounters(std::ostream& out,const Pak& pak) {
    const Package map(pak,arenaPath);
    const auto script=calls(map);
    std::ostringstream ground,air;
    ground<<std::setprecision(8);
    air<<std::setprecision(8);
    // The activation wrappers call the summons in increasing bytecode order.
    // Verify the pairing against the guard, spawner and volume transforms.
    std::vector<std::pair<uint32_t,int32_t>> triggers;
    for (int32_t i=1;i<=static_cast<int32_t>(map.count());++i) {
        const auto type=map.type(i);
        if (type=="BP_ArenaZone_C") teleport_zone(ground,air,map,i);
        if (type!="BP_Activatable_PlayerPresence_C") continue;
        const auto binding=field(map.properties(i),"OnActivation");
        require(read<uint32_t>(binding)==1);
        const auto event=map.serial(map.find(map.fname(binding.subspan(8))));
        require(event.size()>=26);
        const auto call=event.last(26);
        require(call[0]==0x46 && map.object(read<int32_t>(call,1))=="ExecuteUbergraph_Horde_1" &&
                call[5]==0x1d && call[10]==0x16);
        triggers.emplace_back(read<uint32_t>(call,6),i);
    }
    std::sort(triggers.begin(),triggers.end());
    require(triggers.size()==script.summons.size()+1 && map.object(triggers.front().second)=="BP_Activatable_PlayerPresence_2");
    std::ostringstream lua;
    lua<<std::setprecision(8)<<"arena.encounters={\n";
    for (size_t i=0;i<script.summons.size();++i) {
        const auto [guard,spawner]=script.summons[i];
        const auto trigger=triggers[i+1].second;
        const auto p=point(map,guard);
        const auto center=point(map,trigger).pos;
        const auto spawn=point(map,spawner).pos;
        for (size_t j=0;j<3;++j) require(std::abs(spawn[j]-p.pos[j])<0.01f);
        require(center[0]==p.pos[0] && center[1]==p.pos[1]);
        const auto kind=map.type(guard);
        require(kind=="BP_PropGuardCorpse_C" || kind=="BP_PropGuardCorpse_2_C");
        box(lua,map,trigger);
        lua<<"chance="<<std::setprecision(7)<<script.chance<<std::setprecision(8)
           <<",corpse={"<<p.pos[0]<<","<<p.pos[1]<<","<<p.pos[2]<<","<<p.yaw
           <<",'"<<(kind=="BP_PropGuardCorpse_C"?"BP_Corpse_A":"BP_Corpse_B")<<"'},enemies={";
        enemy(lua,map,spawner);
        lua<<"}},\n";
    }
    box(lua,map,triggers.front().second);
    lua<<"exit=true,chance=1,enemies={\n";
    for (auto actor:script.exit) {
        enemy(lua,map,actor);
        lua<<"\n";
    }
    lua<<"}},\n}\n";
    enemy_data(lua,pak);
    out<<"arena.teleports={\n"<<ground.str()<<"}\narena.flyingTeleports={\n"<<air.str()<<"}\n"<<lua.str();
}
} // namespace bg
