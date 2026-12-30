#include "shafts.hpp"
#include "package.hpp"
#include <cmath>
#include <ostream>
#include <string_view>

namespace bg {
namespace {
Bytes field(const std::vector<Prop>& fields, std::string_view name) {
    for (const auto& p:fields) if (p.name==name) return p.data;
    throw std::runtime_error("Missing shaft material parameter "+std::string(name));
}

// Both materials use the same beam geometry in the sequel. The purple
// material used a different shader in UE4, with Speed instead of ScrollSpeed.
void parameters(std::ostream& out,const Pak& pak,const std::string& material) {
    Package m(pak,"Boltgun/Content/FX/Environment/Materials/"+material+".uasset");
    const auto props=m.properties(m.find(material));
    bool color=false;
    for (auto key:{"VectorParameterValues","ScalarParameterValues"}) {
        const auto data=field(props,key);
        const auto count=read<uint32_t>(data);
        if (count>64 || data.size()<53 || m.fname(data.subspan(12))!="StructProperty")
            throw std::runtime_error("Unexpected shaft material array");
        size_t offset=53;
        for (uint32_t i=0;i<count;++i) {
            const auto row=m.tags(data,offset);
            size_t start=0;
            const auto info=m.tags(field(row,"ParameterInfo"),start);
            auto name=m.fname(field(info,"Name"));
            const auto value=field(row,"ParameterValue");
            auto number=[&](size_t index) {
                const auto x=read<float>(value,index*4);
                if (!std::isfinite(x)) throw std::runtime_error("Invalid shaft parameter");
                return x;
            };
            if (name=="Colour") {
                out<<"color={R="<<number(0)<<",G="<<number(1)<<",B="<<number(2)<<",A="<<number(3)<<"},";
                color=true;
            } else {
                if (name=="Speed") name="ScrollSpeed";
                // Spelling of the parameter on the cooked material is intentional.
                if (name=="ScrollSpeed" || name=="TileScale" || name=="Depth Fade Distance" ||
                    name=="Distance Fade In" || name=="Trasparency Strenght")
                    out<<"['"<<name<<"']="<<number(0)<<",";
            }
        }
    }
    if (!color) throw std::runtime_error("Missing shaft color");
}
}

void write_shafts(std::ostream& out,const Pak& pak,const std::vector<Placement>& objects) {
    out<<"arena.shafts={\n";
    for (auto type:{"Square","MultiRay"}) {
        const std::string name=std::string("M_GodRay")+type;
        out<<"{mesh='SM_GodRay"<<type<<"',params={";
        parameters(out,pak,name=="M_GodRaySquare" ? "MI_GodRayMeshTubeBlue" : "MI_GodRayMesh03_PurpleOptimised");
        out<<"},points={\n";
        for (const auto& p:objects) if (p.kind=="mesh" && p.name==name) {
            out<<'{'<<p.x<<','<<p.y<<','<<p.z<<','<<p.pitch<<','<<p.yaw<<','<<p.roll
               <<','<<p.sx<<','<<p.sy<<','<<p.sz<<"},\n";
        }
        out<<"}},\n";
    }
    out<<"}\n";
}
}
