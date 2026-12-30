#include "surfaces.hpp"
#include "package.hpp"

#include <cmath>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace bg {
namespace {

void check(bool ok) {
    if (!ok) throw std::runtime_error("Unsupported UE4 static mesh layout");
}

float half(uint16_t bits) {
    const int exp = (bits >> 10) & 31;
    check(exp != 31);
    const int mantissa = bits & 1023;
    const float value = exp ? std::ldexp(float(1024 + mantissa), exp - 25)
                            : std::ldexp(float(mantissa), -24);
    return (bits & 0x8000) ? -value : value;
}
} // namespace

// The supplied 4.27 cook keeps the highest-detail buffers inline. Skip the
// other LODs and distance fields. All offsets below are relative to the end of
// the tagged properties, and include cooked strip flags.
Surface detail::lod0(Bytes data) {
    check(read<uint32_t>(data) == 0 && read<uint32_t>(data,6) == 1);
    const auto sections = read<uint32_t>(data,44);
    check(sections && sections <= 1024);
    uint64_t triangles = 0;
    for (size_t i = 0; i < sections; ++i)
        triangles += read<uint32_t>(data,56 + i*36);
    check(triangles && triangles <= 2'000'000);

    // Position buffer metadata, followed by a bulk array with repeated stride and count.
    const size_t pos = 62 + 36*sections;
    const auto count = read<uint32_t>(data,pos+4);
    check(count && count <= 1'000'000 && read<uint32_t>(data,pos) == 12 &&
          read<uint32_t>(data,pos+8) == 12 && read<uint32_t>(data,pos+12) == count);
    const size_t vertex = pos + 16 + count*12;
    const auto channels = read<uint32_t>(data,vertex+2);
    const auto full = read<uint32_t>(data,vertex+10);
    check(channels && channels <= 8 && read<uint32_t>(data,vertex+6) == count &&
          full <= 1 && read<uint32_t>(data,vertex+14) == 0 &&
          read<uint32_t>(data,vertex+18) == 8 && read<uint32_t>(data,vertex+22) == count);
    const size_t tangents = vertex + 26;
    const size_t tex = tangents + count*8;
    const size_t uvSize = full ? 8 : 4;
    check(read<uint32_t>(data,tex) == uvSize && read<uint32_t>(data,tex+4) == count*channels);

    const size_t colors = tex + 8 + count*channels*uvSize;
    size_t index = colors + 10;
    if (const auto n = read<uint32_t>(data,colors+6)) {
        check(n == count && read<uint32_t>(data,colors+2) == 4 &&
              read<uint32_t>(data,index) == 4 && read<uint32_t>(data,index+4) == n);
        index += 8 + 4*n;
    }
    const auto wide = read<uint32_t>(data,index);
    const size_t width = wide ? 4 : 2;
    const auto length = read<uint32_t>(data,index+8);
    check(wide <= 1 && read<uint32_t>(data,index+4) == 1 &&
          length == triangles*3*width && index+12+length <= data.size());

    Surface result;
    result.vertices.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const size_t p = pos + 16 + i*12;
        // Tangent X and Z use signed normalized bytes. Z.w is the sign of
        // the original tangent frame, needed by mirrored normal maps.
        const size_t n = tangents + i*8 + 4;
        const float nx = read<int8_t>(data,n), ny = read<int8_t>(data,n+1), nz = read<int8_t>(data,n+2);
        const float norm = std::sqrt(nx*nx + ny*ny + nz*nz);
        const size_t uv = tex + 8 + i*channels*uvSize;
        Surface::Vertex v{read<float>(data,p), read<float>(data,p+4), read<float>(data,p+8),
                          norm ? nx/norm : 0.f, norm ? ny/norm : 0.f, norm ? nz/norm : 1.f,
                          full ? read<float>(data,uv) : half(read<uint16_t>(data,uv)),
                          full ? read<float>(data,uv+4) : half(read<uint16_t>(data,uv+2)),
                          read<int8_t>(data,n-4)/127.f, read<int8_t>(data,n-3)/127.f,
                          read<int8_t>(data,n-2)/127.f, read<int8_t>(data,n+3)<0 ? -1.f : 1.f};
        check(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
              std::isfinite(v.u) && std::isfinite(v.v));
        result.vertices.push_back(v);
    }
    result.indices.reserve(length/width);
    for (size_t j = index+12; j < index+12+length; j += width) {
        const uint32_t id = wide ? read<uint32_t>(data,j) : read<uint16_t>(data,j);
        check(id < count);
        result.indices.push_back(id);
    }
    return result;
}

namespace {
std::string lower(std::string name) {
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
    return name;
}
} // namespace

std::map<std::string, Surface> surfaces(const Pak& pak, const std::vector<Placement>& objects) {
    std::set<std::string> names;
    for (const auto& p : objects) if (p.kind == "mesh") names.insert(p.name);
    std::unordered_map<std::string, std::string> paths;
    for (const auto& entry : pak.files()) {
        if (!entry.path.ends_with(".uasset")) continue;
        const auto start = entry.path.rfind('/') + 1;
        auto key = lower(entry.path.substr(start,entry.path.size()-start-7));
        // Horde references /Engine/BasicShapes/Cylinder, not EngineMeshes/Cylinder.
        if (entry.path.starts_with("Engine/Content/BasicShapes/"))
            paths[key] = entry.path;
        else
            paths.try_emplace(key,entry.path);
    }
    std::map<std::string, Surface> result;
    for (const auto& name : names) {
        auto it = paths.find(lower(name));
        if (it == paths.end()) continue;
        try {
            Package mesh(pak,it->second);
            const auto id = mesh.find(name);
            if (mesh.type(id) != "StaticMesh") continue;
            size_t end = 0;
            mesh.properties(id,&end);
            result.emplace(name,detail::lod0(mesh.serial(id).subspan(end)));
        } catch (const std::runtime_error&) {
            // An unsupported buffer layout should not discard the other meshes.
        } catch (const std::out_of_range&) {
            // Invalid package name or object reference.
        }
    }
    return result;
}
} // namespace bg
