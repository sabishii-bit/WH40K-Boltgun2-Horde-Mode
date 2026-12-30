#include "materials.hpp"
#include "package.hpp"
#include "surfaces.hpp"

#include <algorithm>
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

struct Resolver {
    const Pak& pak;
    Paths files, cache;

    explicit Resolver(const Pak& source) : pak(source) {
        for (const auto& e : pak.files())
            if (e.path.ends_with(".uasset")) files.emplace(lower(e.path),e.path);
    }

    std::string albedo(const std::string& material) {
        if (material.empty()) return {};
        const auto [it,first] = cache.try_emplace(material);
        if (!first) return it->second;
        auto& result = it->second; // Empty while resolving to break inheritance cycles.
        const Package m(pak,material);
        int32_t id = 1;
        while (size_t(id) <= m.count() && m.type(id) != "MaterialInstanceConstant" &&
               m.type(id) != "Material") ++id;
        if (size_t(id) > m.count()) return {};
        const auto props = m.properties(id);

        // Some instances override only a tint or roughness. Their own cached
        // textures contain master defaults, so follow Parent before using them.
        int best = 0;
        rows(m,field(props,"TextureParameterValues"),[&](const Fields& row) {
            auto info = nested(m,field(row,"ParameterInfo"));
            auto key = lower(m.fname(field(info,"Name")));
            int score = (key == "bc" || key == "basecolor" || key == "albedo") ? 3 :
                        key == "tile01_bc" ? 2 : key == "01_bc" ? 1 : 0;
            if (score <= best) return;
            auto value = path(files,m,field(row,"ParameterValue"));
            if (!value.empty()) { best = score; result = std::move(value); }
        });
        if (!result.empty()) return result;
        result = albedo(path(files,m,field(props,"Parent")));
        if (!result.empty()) return result;

        const auto cached = nested(m,field(props,"CachedExpressionData"));
        auto textures = field(cached,"ReferencedTextures");
        if (textures.empty()) textures = field(props,"CachedReferencedTextures");
        if (textures.empty()) return {};
        const auto count = read<uint32_t>(textures);
        if (4 + 4ull*count != textures.size()) return {};
        for (size_t i = 0; i < count; ++i) {
            auto ref = textures.subspan(4+4*i);
            auto texture = lower(m.object(read<int32_t>(ref)));
            // The crate set uses BG and the tinted windows use BC1.
            if (texture.ends_with("_bc") || texture.ends_with("_bc1") || texture == "cratesa_bg") {
                result = path(files,m,ref);
                if (!result.empty()) break;
            }
        }
        return result;
    }
};

struct Usage {
    std::string mesh;
    std::map<std::vector<std::string>, uint64_t> overrides;
};

// The renderer batches by mesh. Pick a single texture by total surface area
// across sections and instances, avoiding a high-poly detail dominating a wall.
double area(const Surface& s, size_t first, size_t count) {
    if (first > s.indices.size() || count > (s.indices.size()-first)/3)
        throw std::runtime_error("Invalid material section");
    auto point = [&](size_t i) -> const Surface::Vertex& { return s.vertices.at(s.indices.at(i)); };
    double sum = 0;
    for (size_t i = first; i < first+3*count; i += 3) {
        const auto& a = point(i);
        const auto& b = point(i+1);
        const auto& c = point(i+2);
        const double x = b.x-a.x, y = b.y-a.y, z = b.z-a.z;
        const double u = c.x-a.x, v = c.y-a.y, w = c.z-a.z;
        sum += std::hypot(y*w-z*v,z*u-x*w,x*v-y*u);
    }
    return sum/2;
}

std::string primary(Resolver& resolver, const Usage& use, const std::string& name) {
    Package mesh(resolver.pak,use.mesh);
    const auto id = mesh.find(name);
    size_t end = 0;
    const auto props = mesh.properties(id,&end);
    std::vector<std::string> defaults;
    rows(mesh,field(props,"StaticMaterials"),[&](const Fields& slot) {
        defaults.push_back(path(resolver.files,mesh,field(slot,"MaterialInterface")));
    });
    auto data = mesh.serial(id).subspan(end);
    auto sections = read<uint32_t>(data,44);
    Surface surface;
    if (sections > 1) surface = detail::lod0(data);
    std::map<std::string,double> weights;
    for (size_t i = 0; i < sections; ++i) {
        const auto slot = read<uint32_t>(data,48+i*36);
        const auto first = read<uint32_t>(data,52+i*36);
        const auto count = read<uint32_t>(data,56+i*36);
        const double coverage = sections == 1 ? 1 : area(surface,first,count);
        for (const auto& [overrides,instances] : use.overrides) {
            std::string material;
            if (slot < overrides.size()) material = overrides[slot];
            if (material.empty() && slot < defaults.size()) material = defaults[slot];
            auto texture = resolver.albedo(material);
            if (!texture.empty()) weights[texture] += coverage * double(instances);
        }
    }
    if (weights.empty()) return {};
    return std::max_element(weights.begin(),weights.end(),
        [](const auto& a,const auto& b){ return a.second < b.second; })->first;
}
} // namespace

std::map<std::string, std::string> materials(const Pak& pak, const std::vector<Placement>& objects) {
    Resolver resolver(pak);
    std::map<std::string,Usage> groups;
    for (const auto& p : objects) if (p.kind == "mesh") groups.try_emplace(p.name);
    Package map(pak,arenaPath);
    for (int32_t i = 1; size_t(i) <= map.count(); ++i) {
        auto type = map.type(i);
        if (type != "StaticMeshComponent" && type != "InstancedStaticMeshComponent" &&
            type != "HierarchicalInstancedStaticMeshComponent") continue;
        size_t end = 0;
        const auto props = map.properties(i,&end);
        const auto ref = field(props,"StaticMesh");
        if (ref.empty()) continue;
        auto it = groups.find(map.object(read<int32_t>(ref)));
        if (it == groups.end()) continue;
        auto& group = it->second;
        group.mesh = path(resolver.files,map,ref);
        std::vector<std::string> overrides;
        auto refs = field(props,"OverrideMaterials");
        if (!refs.empty() && 4 + 4ull*read<uint32_t>(refs) == refs.size())
            for (size_t j = 4; j < refs.size(); j += 4)
                overrides.push_back(path(resolver.files,map,refs.subspan(j)));
        uint32_t instances = 1;
        if (type != "StaticMeshComponent") {
            const auto tail = map.serial(i).subspan(end);
            instances = read<uint32_t>(tail,16+18ull*read<uint32_t>(tail,4));
        }
        group.overrides[overrides] += instances;
    }
    std::map<std::string,std::string> result;
    for (const auto& [name,use] : groups) {
        if (use.mesh.empty()) continue;
        auto color = primary(resolver,use,name);
        if (!color.empty()) result.emplace(name,std::move(color));
    }
    return result;
}
} // namespace bg
