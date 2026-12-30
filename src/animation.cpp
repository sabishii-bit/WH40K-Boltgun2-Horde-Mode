#include "animation.hpp"
#include "package.hpp"
#include <cmath>
#include <stdexcept>

namespace bg {
namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("Unsupported boss animation data");
}
const Prop& field(const std::vector<Prop>& props,const std::string& name) {
    for (const auto& prop:props) if (prop.name==name) return prop;
    throw std::runtime_error("Missing actor property "+name);
}
float number(const std::vector<Prop>& props,const std::string& name) {
    const auto f=read<float>(field(props,name).data);
    require(std::isfinite(f) && f>0 && f<=100000);
    return f;
}
std::string path(const Package& p,int32_t ref) {
    const auto name=p.object(p.outer(ref));
    require(name.starts_with("/Game/") && name.find("..")==std::string::npos);
    return "Boltgun/Content/"+name.substr(6)+".uasset";
}
std::string color(const Pak& pak,const std::string& material) {
    Package instance(pak,material);
    const auto props=instance.properties(1);
    const auto rows=field(props,"TextureParameterValues").data;
    const auto count=read<uint32_t>(rows);
    require(count<=32);
    size_t at=53;
    for (uint32_t i=0;i<count;++i) {
        const auto tag=instance.tags(rows,at);
        size_t start=0;
        const auto info=instance.tags(field(tag,"ParameterInfo").data,start);
        if (instance.fname(field(info,"Name").data)=="BC") {
            const auto ref=read<int32_t>(field(tag,"ParameterValue").data);
            if (!ref && material.ends_with("/MI_Sorcerer_Escape_F_16.uasset")) return {};
            return path(instance,ref);
        }
    }
    throw std::runtime_error("Missing sprite color");
}
}

ActorArt boss_art(const Pak& pak) {
    Package actor(pak,"Boltgun/Content/Blueprints/Enemies/GenericEnemies/Sorcerer/BP_Enemy_Sorcerer.uasset");
    const auto defaults=actor.properties(actor.find("Default__BP_Enemy_Sorcerer_C"));
    const auto sprite=actor.properties(actor.find("SpriteRender"));
    const auto capsule=actor.properties(actor.find("CollisionCylinder"));
    const auto coreRef=read<int32_t>(field(defaults,"CoreNPCDataClass").data);
    Package core(pak,path(actor,coreRef));
    const auto stats=core.properties(core.find("Default__"+actor.object(coreRef)));
    const auto ref=read<int32_t>(field(defaults,"AnimationDataClass").data);
    Package anim(pak,path(actor,ref));
    const auto data=anim.properties(anim.find("Default__"+actor.object(ref)));
    ActorArt out;
    out.size=100*number(data,"TextureSize")/number(sprite,"PPM");
    out.height=number(capsule,"CapsuleHalfHeight");
    out.radius=number(capsule,"CapsuleRadius");
    out.speed=number(stats,"MaxWalkSpeed");
    out.health=number(stats,"MaxHealth");
    out.toughness=read<uint32_t>(field(stats,"Toughness").data);
    require(out.size>out.height*2 && out.size<2000 && out.toughness<=20);
    const auto records=field(data,"Animations").data;
    const auto n=read<uint32_t>(records,4);
    require(!read<uint32_t>(records) && n>0 && n<=64);
    size_t at=8;
    std::map<int32_t,uint32_t> cache;
    for (uint32_t i=0;i<n;++i) {
        const auto length=read<uint32_t>(records,at);
        at+=4;
        require(length>=2 && length<=64 && length<=records.size()-at && !records[at+length-1]);
        std::string name(reinterpret_cast<const char*>(records.data()+at),length-1);
        at+=length;
        const auto clip=anim.tags(records,at);
        const auto rows=field(clip,"Frames").data;
        const auto count=read<uint32_t>(rows);
        require(!out.sequences.contains(name) && count>0 && count<=128);
        const bool uniform=field(clip,"bUseUniformTime").inner=="true";
        size_t cursor=53;
        for (uint32_t j=0;j<count;++j) {
            const auto tags=anim.tags(rows,cursor);
            Frame frame;
            frame.seconds=uniform ? number(clip,"UniformFrameTime") : number(tags,"FrameTime");
            const auto refs=field(tags,"Directions").data;
            const auto views=read<uint32_t>(refs);
            require((views==8 || views==1) && refs.size()==4+4*views);
            for (uint32_t k=0;k<views;++k) {
                auto material=read<int32_t>(refs,4+4*k);
                if (!cache.contains(material)) {
                    auto file=color(pak,path(anim,material));
                    const auto id=static_cast<uint32_t>(out.textures.size()+1);
                    // The last escape frame explicitly clears the sprite.
                    cache[material]=file.empty() ? 0 : out.textures.emplace(file,id).first->second;
                }
                frame.directions.push_back(cache.at(material));
            }
            out.sequences[name].push_back(std::move(frame));
        }
        require(cursor==rows.size());
    }
    require(at==records.size() && !out.textures.empty() && out.textures.size()<=512);
    for (auto key:{"Idle","Movement","Smite","ForceStaff","Spellcast_InfernalGaze","Death","Flinch","Taunt"})
        require(out.sequences.contains(key));
    return out;
}
}
