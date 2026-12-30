#include "lighting.hpp"
#include "geometry.hpp"
#include "package.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>
#include <string_view>

namespace bg {
namespace {
using Fields = std::vector<Prop>;

void check(bool valid) {
    if (!valid) throw std::runtime_error("Unexpected Horde light data");
}

// One Blueprint can supply multiple lights. In particular the chandelier
// has two rect lights facing in opposite directions, with separate offsets.
struct Blueprint {
    Package package;
    std::map<std::string, Fields> defaults;

    Blueprint(const Pak& pak, const std::string& path) : package(pak,path) {
        for (int32_t i=1; size_t(i)<=package.count(); ++i) {
            if (!package.type(i).ends_with("LightComponent")) continue;
            auto name=package.object(i);
            constexpr std::string_view suffix="_GEN_VARIABLE";
            if (name.ends_with(suffix)) name.resize(name.size()-suffix.size());
            else if (!package.object(package.outer(i)).starts_with("Default__")) continue;
            check(defaults.emplace(name,package.properties(i)).second);
        }
    }
};

const Prop* find(const Fields& fields, std::string_view name) {
    for (const auto& p:fields) if (p.name==name) return &p;
    return nullptr;
}

int32_t reference(const Fields& fields, std::string_view name) {
    const auto p=find(fields,name);
    check(p && p->type=="ObjectProperty" && p->data.size()==4);
    const auto id=read<int32_t>(p->data);
    check(id>0);
    return id;
}

Fields with_pose(Fields fields,const Fields& base) {
    for (auto key:{"RelativeLocation","RelativeRotation","RelativeScale3D"})
        if (!find(fields,key))
            if (const auto p=find(base,key)) fields.push_back(*p);
    return fields;
}

// Never resolve a Blueprint's AttachParent object index in the map package.
// Only the level instance may supply an attachment or a map-local reference.
struct Light {
    const Package& map;
    const Package& bp;
    Fields instance;
    const Fields& base;

    const Prop* get(std::string_view key) const {
        if (const auto p=find(instance,key)) return p;
        return find(base,key);
    }

    float number(std::string_view key, float fallback=0) const {
        const auto p=get(key);
        if (!p) return fallback;
        check(p->type=="FloatProperty" && p->data.size()==4);
        const auto v=read<float>(p->data);
        check(std::isfinite(v) && v>=0 && v<=1e7f);
        return v;
    }

    bool flag(std::string_view key, bool fallback) const {
        const auto p=get(key);
        if (!p) return fallback;
        check(p->type=="BoolProperty");
        return p->inner=="true";
    }

    int units() const {
        const auto p=get("IntensityUnits");
        if (!p) return 0; // UE4 native default, distinct from editor spawn settings.
        const auto value=(p==find(instance,"IntensityUnits") ? map : bp).fname(p->data);
        if (value=="ELightUnits::Candelas") return 1;
        if (value=="ELightUnits::Lumens") return 2;
        check(value=="ELightUnits::Unitless");
        return 0;
    }

    Placement pose() const {
        return component_transform(map,with_pose(instance,base));
    }

    std::string pattern() const {
        const auto p=get("LightingPattern");
        if (!p) return {};
        const auto n=read<uint32_t>(p->data);
        check(n<=1024 && p->data.size()==4+4*n);
        if (!n) return {};
        std::ostringstream samples;
        samples<<"{";
        for (uint32_t i=0;i<n;++i) {
            const auto v=read<float>(p->data,4+4*i);
            check(v>=0 && v<=10);
            samples<<v<<',';
        }
        samples<<"}";
        return samples.str();
    }
};

// The artist moved many of the lights independently of their sprites. The
// prop stays at its own root even when its attenuation radius was set to zero.
void fixture_prop(std::ostream& out,const Package& map,int32_t owner,const Package& bp,
                  const Package& chandelier) {
    const auto type=map.type(owner);
    const bool child=type=="BP_BrazierHanging_ChandelierVariant_Unlit_C";
    const bool hanging=child || type=="BP_BrazierHanging_C";
    std::string_view name;
    if (type=="BP_Candle_C") name="BP_Candle";
    else if (type=="BP_SkullPile1_Candles_C") name="BP_SkullPileCandles_A";
    else if (type=="BP_SkullPile2_Candles_C") name="BP_SkullPileCandles_B";
    else if (hanging) name="Hanging";
    else return;
    const auto actor=map.properties(owner);
    const auto root=map.properties(reference(actor,"RootComponent"));
    auto pose=component_transform(map,root);
    if (child) {
        // Each chandelier has three sockets. Their relative transforms
        // live in the chandelier class, absent on the level instances.
        const auto parent=reference(actor,"ParentComponent");
        check(parent==reference(root,"AttachParent") && map.type(parent)=="ChildActorComponent");
        const auto socket=chandelier.find(map.object(parent)+"_GEN_VARIABLE");
        check(chandelier.type(socket)=="ChildActorComponent");
        // The child roots in this cook are identity transforms at the sockets.
        check(!find(root,"RelativeLocation") && !find(root,"RelativeRotation"));
        if (const auto scale=find(root,"RelativeScale3D"))
            for (size_t i=0;i<3;++i) check(std::abs(read<float>(scale->data,i*4)-1)<.0001f);
        pose=component_transform(map,with_pose(map.properties(parent),chandelier.properties(socket)));
    }
    out<<std::setprecision(8)<<"{"<<pose.x<<","<<pose.y<<","<<pose.z<<","<<pose.yaw
       <<",'"<<name<<"',"<<pose.pitch<<","<<pose.roll<<","<<pose.sx<<","<<pose.sy<<","<<pose.sz
       <<",owner="<<owner;
    if (hanging) {
        const auto defaults=bp.properties(bp.find("Default__"+type));
        const auto sprite=with_pose(map.properties(reference(actor,"SpriteRenderComponent")),
                                    bp.properties(reference(defaults,"SpriteRenderComponent")));
        const auto fire=with_pose(map.properties(reference(actor,"PFXSystem")),
                                  bp.properties(reference(defaults,"PFXSystem")));
        auto coord=[](const Fields& fields,std::string_view key,int axis) {
            const auto v=find(fields,key);
            check(v && v->inner=="Vector" && v->data.size()==12);
            const auto f=read<float>(v->data,axis*4);
            check(std::isfinite(f));
            return f;
        };
        const float scale=coord(sprite,"RelativeScale3D",2);
        const float pivot=coord(sprite,"RelativeLocation",2);
        // The original chandelier sprite hangs from its top edge. The
        // sequel's 100 cm quad is centered for both versions.
        out<<",size="<<scale<<",center="<<pivot-(child ? 50*scale : 0)
           <<",fire="<<pivot+coord(fire,"RelativeLocation",2)*scale;
    }
    out<<"},\n";
}

// UE4 FColor on Windows is BGRA in sRGB. SetLightColor takes a linear RGB triplet.
float linear(uint8_t channel) {
    const auto c=channel/255.f;
    return c<=0.04045f ? c/12.92f : std::pow((c+0.055f)/1.055f,2.4f);
}

void purge_gate(std::ostream& out,const Package& map,int32_t owner,const Package& bp) {
    const auto fields=map.properties(reference(map.properties(owner),"BarrierMesh"));
    const auto base=bp.properties(bp.find("BarrierMesh_GEN_VARIABLE"));
    const auto mesh=find(base,"StaticMesh");
    check(mesh && bp.object(read<int32_t>(mesh->data))=="SM_BigPlane_512_");
    const auto p=component_transform(map,with_pose(fields,base));
    // SM_BigPlane_512_ spans local Y [-1280,0] and Z [0,1280].
    // The sequel's plane has a centered pivot and both UV axes reversed.
    check(std::abs(p.pitch)<.01f && std::abs(p.roll)<.01f && std::abs(std::abs(p.yaw)-180)<.01f);
    out<<std::setprecision(8)<<"arena.barrier={"<<p.x<<","<<p.y+640*p.sy<<","<<p.z+640*p.sz
       <<","<<p.yaw<<","<<p.sy*.5f<<","<<p.sz*.5f<<"}\n";
}

void emit(std::ostream& out, const Light& light, std::string_view kind, int32_t owner, bool accent,
          std::map<std::string,size_t>& patterns) {
    if (!light.flag("bVisible",true) || light.flag("bHiddenInGame",false) ||
        !light.flag("bAffectsWorld",true)) return;
    const bool barrier=light.map.type(owner)=="BP_PurgeGate_C";
    // BP_PurgeGate.TurnOn sets this literal over the placed editor value.
    const auto intensity=barrier ? 66193.828125f : light.number("Intensity");
    const auto radius=light.number("AttenuationRadius",1000);
    if (intensity==0 || radius==0) return;
    const auto pos=light.pose();
    const auto color=light.get("LightColor");
    if (color) check(color->inner=="Color" && color->data.size()==4);
    const auto channel=[&](size_t index) { return color ? linear(color->data[index]) : 1.f; };
    const auto temp=light.flag("bUseTemperature",false) ? light.number("Temperature",6500) : 0.f;
    out<<std::boolalpha<<std::setprecision(8)
       <<"{kind='"<<kind<<"',x="<<pos.x<<",y="<<pos.y<<",z="<<pos.z
       <<",pitch="<<pos.pitch<<",yaw="<<pos.yaw<<",roll="<<pos.roll
       <<",intensity="<<intensity<<",radius="<<radius
       <<",r="<<channel(2)<<",g="<<channel(1)<<",b="<<channel(0)
       <<",units="<<light.units()<<",inverse="<<light.flag("bUseInverseSquaredFalloff",true)
       <<",falloff="<<light.number("LightFalloffExponent",8)
       <<",shadow="<<light.flag("CastShadows",!accent)
       <<",source="<<light.number("SourceRadius")<<",length="<<light.number("SourceLength")
       <<",temperature="<<temp<<",indirect="<<light.number("IndirectLightingIntensity",1)
       <<",draw="<<light.number("MaxDrawDistance")<<",fade="<<light.number("MaxDistanceFadeRange");
    if (kind=="spot") {
        out<<",inner="<<light.number("InnerConeAngle")<<",outer="<<light.number("OuterConeAngle",44);
    } else if (kind=="rect") {
        out<<",width="<<light.number("SourceWidth",64)<<",height="<<light.number("SourceHeight",64)
           <<",barnAngle="<<light.number("BarnDoorAngle",88)<<",barnLength="<<light.number("BarnDoorLength",20);
    }
    if (barrier) out<<",barrier=true";
    if (accent) {
        out<<",owner="<<owner;
        if (auto pattern=light.pattern(); !pattern.empty()) {
            const auto index=patterns.try_emplace(pattern,patterns.size()+1).first->second;
            out<<",pattern=patterns["<<index<<"],rate="<<light.number("UpdateRate",.1f);
        }
    }
    out<<"},\n";
}

void post_process(std::ostream& out,const Package& map,int32_t id) {
    const auto fields=map.properties(id);
    const auto settings=find(fields,"Settings");
    const auto unbound=find(fields,"bUnbound");
    check(settings && settings->inner=="PostProcessSettings" && unbound && unbound->inner=="true");
    size_t offset=0;
    const auto props=map.tags(settings->data,offset);
    const auto tint=find(props,"AmbientCubemapTint");
    const auto cube=find(props,"AmbientCubemap");
    check(cube && map.object(read<int32_t>(cube->data))=="White_HDR");
    check(tint && tint->inner=="LinearColor");
    out<<"arena.post={tint={";
    for (size_t i=0;i<4;++i) {
        const auto value=read<float>(tint->data,4*i);
        check(std::isfinite(value));
        out<<"RGBA"[i]<<"="<<value<<",";
    }
    out<<"},settings={";
    // UE omits values equal to the class default even when explicitly
    // overridden. Supply the UE4 defaults for the three omitted fields.
    auto setting=[&](const std::string& key,float fallback=-1.f) {
        const auto enabled=find(props,"bOverride_"+key);
        if (!enabled || enabled->inner!="true") return;
        const auto p=find(props,key);
        const auto value=p ? read<float>(p->data) : fallback;
        check(std::isfinite(value) && (p || fallback>=0.f || key=="BloomThreshold"));
        out<<key<<"="<<value<<",";
    };
    setting("AmbientCubemapIntensity",1);
    setting("BloomIntensity");
    setting("BloomThreshold",-1);
    setting("AutoExposureMinBrightness");
    setting("AutoExposureMaxBrightness");
    setting("AmbientOcclusionIntensity");
    setting("AmbientOcclusionRadius");
    setting("AmbientOcclusionPower");
    setting("AmbientOcclusionBias",3);
    setting("AmbientOcclusionQuality");
    out<<"}}\n";
}
}

void write_lighting(std::ostream& out, const Pak& pak) {
    Package map(pak,arenaPath);
    Package chandelier(pak,"Boltgun/Content/Art/Environments/Kits/IndustrialTech/Models/BP_Chandelier_Industrial_SwingingLights_Braziers_2.uasset");
    std::map<std::string,Blueprint> blueprints;
    std::map<std::string,size_t> patterns;
    std::ostringstream main,accents,fixtures;
    for (int32_t i=1;size_t(i)<=map.count();++i) {
        const auto type=map.type(i);
        if (type=="BGPostProcessVolume") post_process(out,map,i);
        const bool accent=type=="BGAnimatedLightComponent";
        if (!accent && type!="SpotLightComponent" && type!="PointLightComponent" &&
            type!="RectLightComponent") continue;
        const auto actor=map.type(map.outer(i));
        check(actor.ends_with("_C"));
        auto it=blueprints.find(actor);
        if (it==blueprints.end()) {
            const auto suffix="/"+actor.substr(0,actor.size()-2)+".uasset";
            const auto& files=pak.files();
            const auto asset=std::find_if(files.begin(),files.end(),[&](const Entry& file) {
                return file.path.ends_with(suffix);
            });
            check(asset!=files.end());
            it=blueprints.try_emplace(actor,pak,asset->path).first;
        }
        const auto& bp=it->second;
        const auto data=bp.defaults.find(map.object(i));
        check(data!=bp.defaults.end());
        const auto kind=type=="SpotLightComponent" ? "spot" : type=="RectLightComponent" ? "rect" : "point";
        const auto owner=map.outer(i);
        if (actor=="BP_PurgeGate_C") purge_gate(out,map,owner,bp.package);
        if (accent) fixture_prop(fixtures,map,owner,bp.package,chandelier);
        emit(accent ? accents : main,{map,bp.package,map.properties(i),data->second},kind,owner,accent,patterns);
    }
    check(main.tellp()>0);
    out<<"arena.fixtures={\n"<<fixtures.str()<<"}\ndo\nlocal patterns={\n";
    for (const auto& [data,id]:patterns) out<<"["<<id<<"]="<<data<<",\n";
    out<<"}\narena.lights={\n"<<main.str()<<"}\narena.accents={\n"<<accents.str()<<"}\nend\n";
}
}
