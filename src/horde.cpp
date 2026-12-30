#include "horde.hpp"
#include "scripts.hpp"
#include <sstream>
#include <algorithm>
#include <cmath>
#include <set>
#include <iomanip>

namespace bg {
namespace {
using Fields = std::vector<Prop>;
void check(bool ok,const std::string& why) {
    if (!ok) throw std::runtime_error("Horde data: "+why);
}
const Prop& field(const Fields& fields,const std::string& name) {
    for (const auto& p:fields) if (p.name==name) return p;
    throw std::runtime_error("Missing property "+name);
}
template<class T> std::vector<T> array(const Fields& fields,const std::string& key) {
    const auto& p=field(fields,key);
    auto n=read<uint32_t>(p.data);
    check(p.type=="ArrayProperty" && n<1024 && p.data.size()==4+n*sizeof(T),key);
    std::vector<T> v(n);
    for (size_t i=0;i<n;i++) v[i]=read<T>(p.data,4+i*sizeof(T));
    return v;
}

Wave decode_wave(const Pak& pak,const Package& map,int32_t ref) {
    const auto name=map.object(ref);
    auto path=map.object(map.outer(ref));
    check(path.starts_with("/Game/Data/EncounterSystem/"),"Unexpected wave reference "+path);
    Package data(pak,"Boltgun/Content/"+path.substr(6)+".uasset");
    auto props=data.properties(data.find("Default__"+name));
    Wave w{name,read<int32_t>(field(props,"WaveBudget").data),{}};
    check(w.budget>0 && w.budget<=1024,"Bad budget in "+name);
    for (const auto& a:props) {
        // These spellings are the actual UE4 field names in the shipping build.
        if (a.name!="ProcedrualEnemies" && a.name!="ExplictEnemies") continue;
        const bool fixed=a.name=="ExplictEnemies";
        const auto n=read<uint32_t>(a.data);
        // Array count, then an embedded struct FPropertyTag, including a GUID.
        check(a.data.size()>=53 && n<=128 && a.inner=="StructProperty" &&
              data.fname(a.data.subspan(12))=="StructProperty" && a.data[52]==0 &&
              read<uint32_t>(a.data,20)==a.data.size()-53,"Invalid enemy array");
        size_t pos=53;
        for (uint32_t i=0;i<n;++i) {
            auto row=data.tags(a.data,pos);
            Enemy enemy;
            auto type=data.fname(field(row,"Type").data);
            check(type.starts_with("EBGEnemyType::"),"Bad enemy enum "+type);
            enemy.type=type.substr(type.find("::")+2);
            if (fixed) {
                enemy.units=read<int32_t>(field(row,"NumberOfUnits").data);
                check(enemy.units>0 && enemy.units<=128,"Invalid fixed count");
            } else {
                enemy.cost=read<int32_t>(field(row,"Cost").data);
                enemy.weight=read<float>(field(row,"Weight").data);
                check(enemy.cost>0 && std::isfinite(enemy.weight) && enemy.weight>0,"Invalid cost or weight");
            }
            w.enemies.push_back(enemy);
        }
        check(pos==a.data.size(),"Unparsed enemy records");
    }
    check(!w.enemies.empty(),"Empty wave "+name);
    return w;
}

// Resolve names from Boltgun 2's own spawn table instead of assuming enum ordinals survived.
std::string tag_for(std::string type, const std::set<std::string>& tags) {
    if (type=="PlasmagunCultist") type="PlasmaGunCultist";
    // The UE5 spawn table has no cooked Sorcerer. Keep its identity separate
    // from the UE5 combat actor that supplies damage, collision and attacks.
    if (type=="Sorcerer") return "Boltgun.Faction.ChaosUndivided.Sorcerer";
    for (const auto& tag:tags) if (tag.ends_with("."+type)) return tag;
    throw std::runtime_error("Missing sequel enemy type "+type);
}
std::set<std::string> spawn_table(const IoStore& store) {
    for (const auto& c:store.files()) if (c.path.ends_with("/BP_EnemySpawnTable_Default.uasset")) {
        auto data=store.read(c);
        std::istringstream bytes(std::string(reinterpret_cast<const char*>(data.data()),data.size()));
        bytes.seekg(60); // End of the sequel's Zen package summary.
        std::set<std::string> result;
        for (auto& name:readNames(bytes))
            if (name.starts_with("Boltgun.Faction.")) result.insert(name);
        return result;
    }
    throw std::runtime_error("Missing sequel spawn table");
}
std::string asset(const IoStore& target,const std::string& name) {
    if (name.empty()) return {};
    for (const auto& f:target.files()) {
        if (f.path.starts_with("Boltgun2/Content/") && f.path.ends_with("/"+name+".uasset")) {
            auto base=f.path.substr(17);
            return "/Game/"+base.substr(0,base.size()-7)+"."+name+"_C";
        }
    }
    return {};
}
void safe(const std::string& text) {
    check(text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./")==std::string::npos,
          "Unsafe identifier");
}
}

Horde load_horde(const Pak& pak) {
    Package map(pak,arenaPath);
    auto props=map.properties(map.find("Default__Horde_1_C"));
    auto counts=array<int32_t>(props,"Waves in each Round");
    auto delays=array<float>(props,"Round Wave Delay");
    auto bosses=array<int32_t>(props,"Boss Rounds");
    auto weapons=array<int32_t>(props,"End of Round Weapon Rewards");
    auto bonuses=array<int32_t>(props,"End of Round Non Weapon Rewards");
    weapons.insert(weapons.end(),bonuses.begin(),bonuses.end());
    std::vector<std::vector<int32_t>> slots;
    for (std::string key:{"One","Two","Three","Four","Five","Boss"}) {
        slots.push_back(array<int32_t>(props,"Wave "+key+" PWD's"));
        check(slots.back().size()==counts.size(),"Inconsistent wave slots");
    }
    Horde game{read<float>(field(props,"Round Countdown Timer").data),{}};
    Package fog(pak,"Boltgun/Content/Materials/PostProcessing/DepthFog/PPI_DepthFog_Church1.uasset");
    const auto settings=fog.properties(fog.find("PPI_DepthFog_Church1"));
    for (auto group:{"ScalarParameterValues","VectorParameterValues"}) {
        auto data=field(settings,group).data;
        size_t offset=53;
        for (uint32_t i=0;i<read<uint32_t>(data);++i) {
            auto row=fog.tags(data,offset);
            size_t start=0;
            auto info=fog.tags(field(row,"ParameterInfo").data,start);
            auto name=fog.fname(field(info,"Name").data);
            auto value=field(row,"ParameterValue").data;
            if (name=="Tint") for (size_t c=0;c<4;++c) game.tint[c]=read<float>(value,c*4);
            if (name=="MaxDistance") game.distance=read<float>(value);
            if (name=="SkyboxDistance") game.skybox=read<float>(value);
        }
    }
    check(game.distance>0 && game.skybox>=game.distance && game.tint[3]>0 && game.tint[3]<=1,"Invalid depth fog");
    for (auto c:game.tint) check(std::isfinite(c),"Nonfinite fog parameter");
    check(counts.size()==12 && delays.size()==counts.size() && game.countdown>0 && game.countdown<60,"Unsupported round table");
    std::map<int32_t,Wave> cache;
    for (size_t i=0;i<counts.size();i++) {
        check(counts[i]>0 && counts[i]<=5 && delays[i]>0 && delays[i]<120,"Invalid round");
        Round round{delays[i],{},std::find(bosses.begin(),bosses.end(),static_cast<int32_t>(i))!=bosses.end(),{}};
        if (i<weapons.size()) {
            round.reward=map.type(weapons[i]);
            if (round.reward.ends_with("_C")) round.reward.resize(round.reward.size()-2);
        }
        for (size_t j=0;j<slots.size();j++) {
            auto ref=slots[j][i];
            const bool used=j==5 ? round.boss : j<static_cast<size_t>(counts[i]);
            check((map.object(ref)!="Horde_Empty_Wave_C")==used,"Inconsistent round "+std::to_string(i+1));
            if (!used) continue;
            if (!cache.contains(ref)) cache.emplace(ref,decode_wave(pak,map,ref));
            round.waves.push_back(cache.at(ref));
        }
        game.rounds.push_back(std::move(round));
    }
    return game;
}

void write_lua(std::ostream& out,const Horde& game,const IoStore& target) {
    auto tags=spawn_table(target);
    const auto carrier=tag_for("ScarabOccultTerminator",tags);
    safe(carrier);
    out<<"local campaign = {countdown="<<game.countdown<<", rounds={\n";
    for (const auto& r:game.rounds) {
        auto reward=asset(target,r.reward);
        safe(reward);
        out<<"{delay="<<r.delay<<", boss="<<(r.boss?"true":"false")<<", reward='"<<reward<<"', waves={\n";
        for (const auto& w:r.waves) {
            safe(w.name);
            out<<"  {name='"<<w.name<<"', budget="<<w.budget<<", enemies={\n";
            for (const auto& e:w.enemies) {
                auto tag=tag_for(e.type,tags);
                safe(tag);
                out<<"    {tag='"<<tag<<"', cost="<<e.cost<<", units="<<e.units<<", weight="<<std::setprecision(8)<<e.weight<<"},\n";
            }
            out<<"  }},\n";
        }
        out<<"}},\n";
    }
    out<<"}}\n";
    out<<"campaign.carrier='"<<carrier<<"'\n";
    out<<"campaign.fog={distance="<<game.distance<<",skybox="<<game.skybox<<",tint={R="<<game.tint[0]
       <<",G="<<game.tint[1]<<",B="<<game.tint[2]<<",A="<<game.tint[3]<<"}}\n";
}
}
