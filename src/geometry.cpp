#include "geometry.hpp"
#include "package.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <unordered_map>

namespace bg {
namespace {
using Fields = std::vector<Prop>;
constexpr float deg = std::numbers::pi_v<float> / 180.f;

struct Vec {
    float x, y, z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator*(float s) const { return {x*s,y*s,z*s}; }
    float dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    Vec cross(Vec b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    Vec unit() const {
        const auto n = length();
        if (!(n > 1e-6f)) throw std::runtime_error("Invalid zero-length mesh axis");
        return *this * (1.f / n);
    }
};

// UE uses row vectors. Each basis vector below already contains its scale.
struct Frame {
    Vec x, y, z, origin;
    Vec vector(Vec p) const { return x*p.x + y*p.y + z*p.z; }
    Vec point(Vec p) const { return origin + vector(p); }
    Frame compose(const Frame& child) const {
        return {vector(child.x),vector(child.y),vector(child.z),point(child.origin)};
    }
    Placement placement(std::string kind, std::string name) const {
        // FRotator is a proper rotation. Carry reflections in the X scale.
        const float sign = x.cross(y).dot(z) < 0 ? -1.f : 1.f;
        const Vec forward = x.unit()*sign;
        const float pitch = std::atan2(forward.z, std::hypot(forward.x, forward.y));
        const float yaw = std::atan2(forward.y, forward.x);
        const Vec side{-std::sin(yaw),std::cos(yaw),0};
        const float roll = std::atan2(z.unit().dot(side), y.unit().dot(side));
        return {std::move(kind),std::move(name),origin.x,origin.y,origin.z,
                pitch/deg,yaw/deg,roll/deg,sign*x.length(),y.length(),z.length()};
    }
};

Frame frame(Vec pos, Vec angles, Vec scale) {
    const float cp=std::cos(angles.x*deg), sp=std::sin(angles.x*deg);
    const float cy=std::cos(angles.y*deg), sy=std::sin(angles.y*deg);
    const float cr=std::cos(angles.z*deg), sr=std::sin(angles.z*deg);
    return {Vec{cp*cy,cp*sy,sp} * scale.x,
            Vec{sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp} * scale.y,
            Vec{-cr*sp*cy-sr*sy,sr*cy-cr*sp*sy,cr*cp} * scale.z, pos};
}

Bytes field(const Fields& fields, std::string_view name) {
    for (const auto& f : fields) if (f.name == name) return f.data;
    return {};
}

Vec vector_at(Bytes bytes, std::size_t offset = 0) {
    Vec v{read<float>(bytes,offset),read<float>(bytes,offset+4),read<float>(bytes,offset+8)};
    if (!(v.length() < 1e7f)) throw std::runtime_error("Out-of-range UE4 vector");
    return v;
}

Vec vector_field(const Fields& fields, std::string_view name, Vec fallback = {}) {
    const auto data = field(fields,name);
    return data.empty() ? fallback : vector_at(data);
}

Frame transform(const Package& map, const Fields& fields, int depth=0) {
    if (depth > 32) throw std::runtime_error("Invalid UE4 attachment chain");
    const auto local = frame(vector_field(fields,"RelativeLocation"),
                             vector_field(fields,"RelativeRotation"),
                             vector_field(fields,"RelativeScale3D",{1,1,1}));
    if (const auto ref=field(fields,"AttachParent"); !ref.empty()) {
        const auto parent = read<int32_t>(ref);
        if (parent>0) return transform(map,map.properties(parent),depth+1).compose(local);
    }
    return local;
}

// The six hanging lights inherit their ceiling hardware from the same
// Blueprint. The map stores the suspended mesh and both cable offsets, but
// omits the wheel's mesh and transform because they match the template.
void chandelier_supports(const Pak& pak, const Package& map, const std::vector<int32_t>& owners,
                          std::vector<Placement>& result) {
    if (owners.empty()) return;
    Package bp(pak,"Boltgun/Content/Art/Environments/Kits/IndustrialTech/Models/"
                   "BP_Chandelier_Industrial_SwingingLights_Braziers_2.uasset");
    const auto wheel=bp.properties(bp.find("Attachment_GEN_VARIABLE"));
    const auto wire=bp.properties(bp.find("Cable_GEN_VARIABLE"));
    const auto mesh=read<int32_t>(field(wheel,"StaticMesh"));
    const auto path=bp.object(bp.outer(mesh));
    const auto width=read<float>(field(wire,"CableWidth"));
    const auto tiling=read<float>(field(wire,"TileMaterial"));
    const auto materials=field(wire,"OverrideMaterials");
    const auto material=bp.object(read<int32_t>(materials,4));
    size_t offset=0;
    const auto target=bp.tags(field(wire,"AttachEndTo"),offset);
    const auto endName=bp.fname(field(target,"ComponentProperty"));
    if (!path.starts_with("/Game/") || path.find("..")!=std::string::npos ||
        !(width>0 && width<=1000 && tiling>0 && tiling<=1000) || read<uint32_t>(materials)!=1)
        throw std::runtime_error("Invalid chandelier support defaults");

    for (auto owner:owners) {
        const auto actor=map.properties(owner);
        const auto attachment=read<int32_t>(field(actor,"Attachment"));
        auto top=map.properties(attachment);
        const auto cable=map.properties(read<int32_t>(field(actor,"Cable")));
        const auto bottom=map.properties(read<int32_t>(field(actor,endName)));
        if (read<int32_t>(field(cable,"AttachParent"))!=attachment)
            throw std::runtime_error("Unexpected chandelier cable attachment");
        // Inherit only value fields. Object references in the Blueprint
        // (including the wheel mesh) belong to a different package.
        for (const auto& p:wheel)
            if ((p.name=="RelativeLocation" || p.name=="RelativeRotation" || p.name=="RelativeScale3D")
                && field(top,p.name).empty()) top.push_back(p);
        const auto mount=transform(map,top);
        if (field(top,"StaticMesh").empty()) {
            auto support=mount.placement("mesh",bp.object(mesh));
            support.inheritedMesh="Boltgun/Content/"+path.substr(6)+".uasset";
            result.push_back(std::move(support));
        }
        // CableComponent stores EndLocation relative to AttachEndTo, not
        // relative to the wheel. Two chandeliers have lowered mesh pivots.
        const auto start=mount.point(vector_at(field(cable,"RelativeLocation")));
        const auto end=transform(map,bottom).point(vector_at(field(cable,"EndLocation")));
        Placement chain{"chain",material,start.x,start.y,start.z,0,0,0,width*mount.x.length(),tiling,1};
        chain.end={end.x,end.y,end.z};
        result.push_back(std::move(chain));
    }
}

uint32_t door_id(const std::string& actor) {
    if (actor=="BP_Activatable_Door_Ambull_Secret") return 200;
    if (actor=="BP_Activatable_Container_Door") return 1;
    for (uint32_t i=2; i<=13; ++i)
        if (actor=="BP_Activatable_Container_Door"+std::to_string(i)) return i;
    // The first gate's two actors have numbered FName instances in this cook.
    if (actor=="BP_Activatable_Door5_12") return 105;
    if (actor=="BP_Activatable_Door6_13") return 106;
    for (uint32_t i=7; i<=18; ++i)
        if (actor=="BP_Activatable_Door"+std::to_string(i)) return 100+i;
    throw std::runtime_error("Unknown Horde door "+actor);
}

void door_motion(const Package& map, int32_t owner, const Frame& closed, Placement& p) {
    p.door=door_id(map.object(owner));
    const auto endpoint=read<int32_t>(field(map.properties(owner),"DoorEndPoint"));
    const auto open=transform(map,map.properties(endpoint));
    const auto dest=open.placement("mesh",p.name);
    p.end={dest.x,dest.y,dest.z,dest.pitch,dest.yaw,dest.roll};
    if (p.door<=13) {
        // Container flaps pitch past -90 degrees about the hinge. Recover the
        // signed angle so interpolating Euler angles won't flip yaw and roll.
        p.end[3]=std::atan2(open.x.z,open.x.dot(closed.x.unit()))/deg;
        p.end[4]=p.yaw;
        p.end[5]=p.roll;
    }
}

void instances(Bytes tail, const Frame& component, const std::string& name,
               std::vector<Placement>& result) {
    // The Horde cook has no object GUID, no painted vertex buffers and one
    // 18-byte lighting record per LOD. The ISM bulk array uses 4x4 float rows.
    const auto lods=read<uint32_t>(tail,4);
    const auto start=8+18ull*lods;
    if (read<uint32_t>(tail)!=0 || lods>8 || read<uint32_t>(tail,start)!=1 ||
        read<uint32_t>(tail,start+4)!=64) throw std::runtime_error("Unsupported ISM layout");
    const auto count=read<uint32_t>(tail,start+8);
    if (start+12+64ull*count>tail.size() || count>100000)
        throw std::runtime_error("Invalid ISM array");
    for (std::size_t j=0; j<count; ++j) {
        auto m=tail.subspan(start+12+64*j,64);
        if (read<float>(m,60)!=1.f) throw std::runtime_error("Invalid ISM affine matrix");
        Frame local{vector_at(m),vector_at(m,16),vector_at(m,32),vector_at(m,48)};
        result.push_back(component.compose(local).placement("mesh",name));
    }
}

struct Bounds { Vec center, extent; };
Bounds mesh_bounds(const Pak& pak, const std::string& name, const std::string& path) {
    Package mesh(pak,path);
    const auto bounds=field(mesh.properties(mesh.find(name)),"ExtendedBounds");
    std::size_t offset=0;
    auto fields=mesh.tags(bounds,offset);
    return {vector_field(fields,"Origin"),vector_at(field(fields,"BoxExtent"))};
}

// Avoid treating doors, arches, decorative trim and occlusion volumes as solids.
bool structure(std::string_view name) {
    return name.starts_with("SM_Floor") || name.starts_with("SM_Wall_") ||
           name.starts_with("SM_Gothic_Floor_") || name.starts_with("SM_WallStairs") ||
           name.starts_with("SM_GothicStone_Pillar") || name.starts_with("SM_GothicMetal_Pillar") ||
           name.starts_with("SM_CrateGeneric") || name == "M_Podium_Pickups_Wide" ||
           name.starts_with("SM_Container_Rect") || name == "SM_Container_Open" ||
           name == "SM_Stairs_640x640x320_";
}

Placement block(const Placement& p, Bounds bounds) {
    const auto f=frame({p.x,p.y,p.z},{p.pitch,p.yaw,p.roll},{p.sx,p.sy,p.sz});
    auto center=f.point(bounds.center);
    const auto extent=bounds.extent;
    auto x=f.x*(extent.x*2.f), y=f.y*(extent.y*2.f), z=f.z*(extent.z*2.f);
    if (p.name=="SM_Gothic_Floor_Platform_A_1280x1280_Slanted_x160_") {
        // The high central platform rises 160 cm along local X. A full
        // bounding box here would put a spawn point inside the player's capsule.
        const auto rise=f.z*160.f;
        center=f.point({bounds.center.x,bounds.center.y,80.f});
        x=x+rise;
        auto normal=x.cross(y).unit();
        if (normal.dot(z)<0) normal=normal*(-1);
        z=normal*120.f;
        center=center+z*(-.5f);
    } else if (p.name=="SM_Stairs_640x640x320_") {
        // Local -Y is uphill. Join the two landings using a continuous ramp.
        y=y+z*(-1);
        Vec normal=x.cross(y).unit();
        if (normal.dot(z)<0) normal=normal*(-1);
        z=normal*16.f;
        center=center+z*(-.5f);
    } else {
        // Source floors/walls are often planes. Give them collision thickness,
        // keeping the top of a floor at the exact source elevation.
        if (x.length()<8.f) x=f.x.unit()*8.f;
        if (y.length()<8.f) y=f.y.unit()*8.f;
        if (z.length()<8.f) {
            auto normal=f.z.unit();
            if (normal.z<0) normal=normal*(-1);
            center=center+normal*((z.length()-8.f)*.5f);
            z=normal*8.f;
        }
    }
    auto proxy=Frame{x*.01f,y*.01f,z*.01f,center}.placement("mesh",p.name);
    proxy.sx=std::abs(proxy.sx); // Cubes have mirror symmetry.
    return proxy;
}
} // namespace

Placement component_transform(const Package& map, const std::vector<Prop>& fields) {
    return transform(map,fields).placement("","");
}

std::vector<Placement> placements(const Pak& pak) {
    Package map(pak,arenaPath);
    std::vector<Placement> result;
    std::vector<int32_t> chandeliers;
    for (std::int32_t i=1; i<=static_cast<std::int32_t>(map.count()); ++i) {
        auto type=map.type(i);
        const bool instanced=type=="InstancedStaticMeshComponent" ||
                             type=="HierarchicalInstancedStaticMeshComponent";
        if (instanced || type=="StaticMeshComponent") {
            const auto owner=map.outer(i);
            const bool door=!instanced && owner>0 && map.type(owner)=="BP_Activatable_Door_C";
            // The endpoint preview contains the same mesh as the movable leaf.
            if (door && map.object(i)=="<EndPoint>") continue;
            std::size_t end=0;
            auto fields=map.properties(i,&end);
            auto ref=field(fields,"StaticMesh");
            if (ref.empty() || !read<int32_t>(ref)) continue;
            const auto name=map.object(read<int32_t>(ref));
            const auto component=transform(map,fields);
            if (instanced) instances(map.serial(i).subspan(end),component,name,result);
            else {
                auto p=component.placement("mesh",name);
                if (door && map.object(i)=="<Door>") door_motion(map,owner,component,p);
                result.push_back(std::move(p));
            }
            continue;
        }
        std::string kind;
        if (type=="BP_Chandelier_Industrial_SwingingLights_Braziers_2_C") {
            chandeliers.push_back(i);
            continue;
        }
        if (type=="PlayerStart") kind="player";
        else if (type=="BP_EncounterSpawnPoint_C") kind="spawn";
        else if (type.starts_with("BP_") && type.ends_with("_C") &&
                 type.find("Pickup")!=std::string::npos) kind="pickup";
        else if (type=="BP_Activatable_ShootableButton_C") kind="button";
        else if (type=="BP_Activatable_Switch_C") kind="switch";
        // Standalone destructibles.
        else if (type=="BP_ExplosiveBarrel_C" || type=="BP_ExplosiveBarrel2_C" ||
                 type=="BP_EnergyPylon_Orange_C" || type=="BP_EnergyPylon_Red_C" ||
                 type=="BP_EnergyPylon_Purple_C" || type=="BP_Brazier_C" ||
                 type=="BP_BrazierBarrel_C" || type=="BP_ServoScrap_C" ||
                 type=="BP_PropCables_C" || type=="BP_PropCasings_C") kind="prop";
        else continue;
        const auto root=read<int32_t>(field(map.properties(i),"RootComponent"));
        const auto name=(kind=="pickup" || kind=="prop") ? type.substr(0,type.size()-2) : map.object(i);
        result.push_back(transform(map,map.properties(root)).placement(kind,name));
        if (kind=="prop") result.back().owner=i;
    }
    chandelier_supports(pak,map,chandeliers,result);
    return result;
}

std::vector<Placement> boxes(const Pak& pak, const std::vector<Placement>& input) {
    std::unordered_map<std::string, std::string> paths;
    for (const auto& e : pak.files()) {
        if (!e.path.ends_with(".uasset")) continue;
        const auto pos=e.path.rfind('/')+1;
        auto name=e.path.substr(pos,e.path.size()-pos-7);
        if (structure(name)) paths.emplace(name,e.path);
    }
    std::unordered_map<std::string,Bounds> bounds;
    std::vector<Placement> result;
    for (const auto& p : input) {
        if (p.kind!="mesh" || !structure(p.name)) continue;
        if (!bounds.contains(p.name)) bounds[p.name]=mesh_bounds(pak,p.name,paths.at(p.name));
        const auto b=bounds.at(p.name);
        if (p.name.starts_with("SM_Container") && p.name.ends_with("_Open")) {
            // Leave each end open for passage and room for the pickups inside.
            // A single solid would bury those pickups.
            const auto e=b.extent;
            for (float sign : {-1.f,1.f}) {
                result.push_back(block(p,{b.center+Vec{0,0,sign*(e.z-8)}, {e.x,e.y,8}}));
                result.push_back(block(p,{b.center+Vec{0,sign*(e.y-8),0}, {e.x,8,e.z-16}}));
            }
        } else {
            auto cube=block(p,b);
            if (std::max({cube.sx,cube.sy,cube.sz})<=52.f) result.push_back(std::move(cube));
        }
    }
    return result;
}
} // namespace bg
