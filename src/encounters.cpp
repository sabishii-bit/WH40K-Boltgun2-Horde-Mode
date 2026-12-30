#include "encounters.hpp"
#include "package.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string_view>

namespace bg {
namespace {
using Fields = std::vector<Prop>;
using Vec = std::array<float,3>;

void require(bool valid) {
    if (!valid) throw std::runtime_error("Unsupported Horde player-presence encounter");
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
    // The activation wrappers call the summons in increasing bytecode order.
    // Verify the pairing against the guard, spawner and volume transforms.
    std::vector<std::pair<uint32_t,int32_t>> triggers;
    for (int32_t i=1;i<=static_cast<int32_t>(map.count());++i) {
        if (map.type(i)!="BP_Activatable_PlayerPresence_C") continue;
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
    out<<lua.str();
}
} // namespace bg
