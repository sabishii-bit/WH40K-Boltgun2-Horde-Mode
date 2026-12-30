#include "materials.hpp"
#include "package.hpp"

#include <cmath>
#include <string_view>
#include <unordered_map>

namespace bg {
namespace {
using Fields = std::vector<Prop>;
using Paths = std::unordered_map<std::string, std::string>;

std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A');
    return s;
}

Bytes field(const Fields& props, std::string_view name) {
    for (const auto& p : props) if (p.name == name) return p.data;
    return {};
}

Fields nested(const Package& package, Bytes b) {
    if (b.empty()) return {};
    size_t offset = 0;
    return package.tags(b,offset);
}

// The cooked struct arrays start with a count and an inner FPropertyTag.
template<class F> void rows(const Package& package, Bytes b, F visit) {
    if (b.empty()) return;
    const auto n = read<uint32_t>(b);
    if (!n) return;
    if (n > 4096 || b.size() < 53 || package.fname(b.subspan(12)) != "StructProperty" ||
        read<uint32_t>(b,20) != b.size()-53 || b[52])
        throw std::runtime_error("Unexpected material property layout");
    size_t offset = 53;
    for (uint32_t i = 0; i < n; ++i) visit(package.tags(b,offset));
}

// Resolve the import's parent package rather than guessing paths from filenames.
std::string path(const Paths& files, const Package& p, Bytes ref) {
    if (ref.empty()) return {};
    const auto id = read<int32_t>(ref);
    if (id >= 0) return {};
    auto outer = p.object(p.outer(id));
    if (outer.starts_with("/Game/")) outer = "Boltgun/Content/" + outer.substr(6);
    else if (outer.starts_with("/Engine/")) outer = "Engine/Content/" + outer.substr(8);
    else return {};
    const auto it = files.find(lower(outer + ".uasset"));
    return it == files.end() ? std::string{} : it->second;
}

struct Resolved {
    MaterialSection section;
    float power=1;
};

std::string key(const Package& p, const Fields& row) {
    return lower(p.fname(field(nested(p,field(row,"ParameterInfo")),"Name")));
}

float number(Bytes data, size_t offset=0) {
    auto v=read<float>(data,offset);
    if (!std::isfinite(v)) throw std::runtime_error("Non-finite material parameter");
    return v;
}

// A master material can reference multiple texture sets. Match the associated
// packed map and normal to the selected base colour, not to a detail overlay.
void defaults(MaterialSection& s, const Paths& files, const Package& m, const Fields& props,
              bool plainWindow) {
    const auto cached=nested(m,field(props,"CachedExpressionData"));
    auto refs=field(cached,"ReferencedTextures");
    if (refs.empty()) refs=field(props,"CachedReferencedTextures");
    if (refs.empty() || 4+4ull*read<uint32_t>(refs)!=refs.size()) return;
    std::string base;
    for (size_t i=4;i<refs.size();i+=4) {
        auto ref=refs.subspan(i);
        auto name=lower(m.object(read<int32_t>(ref)));
        if (plainWindow && name!="stainedglass_plain_bc") continue;
        if (name.ends_with("_bc") || name.ends_with("_bc1") || name=="cratesa_bg") {
            s.color=path(files,m,ref);
            if (!s.color.empty()) {
                base=name.substr(0,name.rfind('_'));
                break;
            }
        }
    }
    if (base.empty()) return;
    for (size_t i=4;i<refs.size();i+=4) {
        auto ref=refs.subspan(i);
        auto name=lower(m.object(read<int32_t>(ref)));
        if (name==base+"_n") s.normal=path(files,m,ref);
        if (name==base+"_reao") s.mask=path(files,m,ref);
    }
}

struct Resolver {
    const Pak& pak;
    Paths files;
    std::map<std::string,Resolved> cache;

    explicit Resolver(const Pak& source) : pak(source) {
        for (const auto& e : pak.files())
            if (e.path.ends_with(".uasset")) files.emplace(lower(e.path),e.path);
    }

    Resolved resolve(const std::string& material) {
        if (material.empty()) return {};
        auto [it,first]=cache.try_emplace(material);
        auto& result=it->second; // Empty until resolved, to break inheritance cycles.
        if (!first) return result;
        const Package m(pak,material);
        int32_t id=1;
        while (size_t(id)<=m.count() && m.type(id)!="MaterialInstanceConstant" &&
               m.type(id)!="Material") ++id;
        if (size_t(id)>m.count()) return {};
        const auto props=m.properties(id);
        result=resolve(path(files,m,field(props,"Parent")));
        auto& s=result.section;
        const bool plain=lower(material).find("/mi_stainedglass_plain_")!=std::string::npos;
        if (s.color.empty() || plain) defaults(s,files,m,props,plain);

        // Prefer named parameters over cached master defaults. Tile layers
        // use matching BC/N/REAO sets and take priority over blend details.
        int colorRank=0, normalRank=0, maskRank=0;
        rows(m,field(props,"TextureParameterValues"),[&](const Fields& row) {
            auto name=key(m,row);
            int rank=3;
            if (name.starts_with("tile01_")) { name.erase(0,7); rank=2; }
            else if (name.starts_with("01_")) { name.erase(0,3); rank=1; }
            const auto texture=path(files,m,field(row,"ParameterValue"));
            if (texture.empty()) return;
            if ((name=="bc" || name=="basecolor" || name=="albedo") && rank>colorRank) {
                s.color=texture;
                colorRank=rank;
            } else if ((name=="n" || name=="normal") && rank>normalRank) {
                s.normal=texture;
                normalRank=rank;
            } else if (name=="reao" && rank>maskRank) {
                s.mask=texture;
                maskRank=rank;
            }
        });
        rows(m,field(props,"VectorParameterValues"),[&](const Fields& row) {
            auto name=key(m,row);
            if (name!="tint" && name!="emissive colour") return;
            auto& value=name=="tint" ? s.tint : s.glow;
            const auto data=field(row,"ParameterValue");
            if (data.empty()) { value={}; return; }
            for (size_t c=0;c<4;++c) value[c]=number(data,c*4);
        });
        rows(m,field(props,"ScalarParameterValues"),[&](const Fields& row) {
            auto name=key(m,row);
            auto data=field(row,"ParameterValue");
            float value=data.empty()?0.f:number(data);
            if (name=="emissive power") result.power=value;
            if (name=="brightness") s.brightness=value;
            if (name=="roughness") s.roughness=value;
        });
        // The neutral placeholders are single-pixel maps with no detail.
        if (s.normal.ends_with("/Flat_N.uasset")) s.normal.clear();
        if (s.mask.ends_with("/Flat_REAO.uasset")) s.mask.clear();
        return result;
    }
};

struct Usage {
    std::string mesh;
    using Appearance=std::pair<std::vector<std::string>,bool>;
    std::map<Appearance,std::vector<size_t>> overrides;
    size_t expected=0,seen=0;
};

std::vector<MaterialBatch> batches(Resolver& resolver,const Usage& use,const std::string& name) {
    Package mesh(resolver.pak,use.mesh);
    const auto id=mesh.find(name);
    size_t end=0;
    const auto props=mesh.properties(id,&end);
    std::vector<std::string> slots;
    rows(mesh,field(props,"StaticMaterials"),[&](const Fields& slot) {
        slots.push_back(path(resolver.files,mesh,field(slot,"MaterialInterface")));
    });
    const auto data=mesh.serial(id).subspan(end);
    const auto sections=read<uint32_t>(data,44);
    if (!sections || sections>1024) throw std::runtime_error("Invalid section count");
    std::vector<MaterialBatch> result;
    for (const auto& [appearance,instances]:use.overrides) {
        const auto& [overrides,shadow]=appearance;
        if (instances.empty()) continue;
        uint32_t next=0, covered=0;
        MaterialBatch batch;
        batch.castsShadow=shadow;
        for (size_t i=0;i<sections;++i) {
            auto slot=read<uint32_t>(data,48+i*36);
            auto first=read<uint32_t>(data,52+i*36);
            auto triangles=read<uint32_t>(data,56+i*36);
            if (!triangles) continue;
            if (first!=next || triangles>(6'000'000-next)/3)
                throw std::runtime_error("Invalid material section for "+name);
            next+=3*triangles;
            std::string mat;
            if (slot<overrides.size()) mat=overrides[slot];
            if (mat.empty() && slot<slots.size()) mat=slots[slot];
            auto binding=resolver.resolve(mat);
            auto& s=binding.section;
            if (s.color.empty()) continue;
            s.first=first;
            s.count=3*triangles;
            covered+=s.count;
            for (size_t c=0;c<3;c++) s.glow[c]*=binding.power;
            batch.sections.push_back(std::move(s));
        }
        // SM_Plane_256__ is reused for spit, a fog plane and an unlit
        // occluder. Only the first is a solid-textured surface. Never lose
        // triangles (and their collision) on a partially resolved mesh.
        if (!covered && name=="SM_Plane_256__") continue;
        if (!covered || covered!=next) throw std::runtime_error("Incomplete material coverage for "+name);
        batch.instances=instances;
        result.push_back(std::move(batch));
    }
    return result;
}
} // namespace

std::map<std::string,std::vector<MaterialBatch>> materials(const Pak& pak,const std::vector<Placement>& objects) {
    Resolver resolver(pak);
    std::map<std::string,Usage> groups;
    for (const auto& p:objects) if (p.kind=="mesh") ++groups[p.name].expected;
    Package map(pak,arenaPath);
    // Match geometry.cpp's component traversal exactly, including the ISM
    // expansion and the ignored preview copy of each animated door.
    for (int32_t i=1;size_t(i)<=map.count();++i) {
        const auto type=map.type(i);
        if (type!="StaticMeshComponent" && type!="InstancedStaticMeshComponent" &&
            type!="HierarchicalInstancedStaticMeshComponent") continue;
        const auto owner=map.outer(i);
        if (type=="StaticMeshComponent" && owner>0 && map.type(owner)=="BP_Activatable_Door_C" &&
            map.object(i)=="<EndPoint>") continue;
        size_t end=0;
        const auto props=map.properties(i,&end);
        const auto ref=field(props,"StaticMesh");
        if (ref.empty() || !read<int32_t>(ref)) continue;
        auto it=groups.find(map.object(read<int32_t>(ref)));
        if (it==groups.end()) continue;
        auto& group=it->second;
        group.mesh=path(resolver.files,map,ref);
        std::vector<std::string> overrides;
        auto refs=field(props,"OverrideMaterials");
        if (!refs.empty()) {
            if (4+4ull*read<uint32_t>(refs)!=refs.size())
                throw std::runtime_error("Invalid material override array");
            for (size_t j=4;j<refs.size();j+=4)
                overrides.push_back(path(resolver.files,map,refs.subspan(j)));
        }
        uint32_t count=1;
        if (type!="StaticMeshComponent") {
            const auto tail=map.serial(i).subspan(end);
            count=read<uint32_t>(tail,16+18ull*read<uint32_t>(tail,4));
        }
        if (count>group.expected-group.seen) throw std::runtime_error("Extra mesh instances");
        // Collision is unrelated to shadows. Decorative trim and rubble
        // still cast onto nearby walls even when the player can pass.
        bool shadow=true;
        for (const auto& f:props)
            if ((f.name=="CastShadow" || f.name=="bCastDynamicShadow") && f.inner=="false")
                shadow=false;
        auto& indices=group.overrides[{overrides,shadow}];
        for (size_t j=0;j<count;++j) indices.push_back(group.seen++);
    }
    // placements() appends inherited fixtures after the map components.
    // These use the original mesh's default slots without level overrides.
    for (const auto& p:objects) if (!p.inheritedMesh.empty()) {
        auto& group=groups.at(p.name);
        if (group.seen>=group.expected || (!group.mesh.empty() && group.mesh!=p.inheritedMesh))
            throw std::runtime_error("Unexpected inherited mesh "+p.name);
        group.mesh=p.inheritedMesh;
        group.overrides[{{},true}].push_back(group.seen++);
    }
    std::map<std::string,std::vector<MaterialBatch>> result;
    for (const auto& [name,use]:groups) {
        if (use.seen!=use.expected) throw std::runtime_error("Missing instances for "+name);
        if (use.mesh.empty() || name.starts_with("M_GodRay") || name.starts_with("OG_Cube_corner")) continue;
        auto resolved=batches(resolver,use,name);
        if (!resolved.empty()) result.emplace(name,std::move(resolved));
    }
    return result;
}
} // namespace bg
