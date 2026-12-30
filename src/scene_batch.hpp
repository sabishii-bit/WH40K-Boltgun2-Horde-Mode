#pragma once
#include "surfaces.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <string_view>

namespace bg::scene {
// LuaMadeSimple's string getter stops at a NUL. Quote only the two reserved
// bytes at that boundary. The reader's binary scene format is unchanged.
inline std::vector<uint8_t> unpack(std::string_view src) {
    if (src.empty() || src.size()>32*1024*1024) throw std::runtime_error("Invalid buffer size");
    std::vector<uint8_t> bytes;
    bytes.reserve(src.size());
    for (size_t i=0;i<src.size();++i) {
        auto b=static_cast<uint8_t>(src[i]);
        if (b==1) {
            if (++i==src.size() || (src[i]!=1 && src[i]!=2)) throw std::runtime_error("Invalid escape");
            b=static_cast<uint8_t>(src[i]-1);
        }
        bytes.push_back(b);
    }
    return bytes;
}

struct Vector { double x,y,z; };
struct UV { double u,v; };
struct Tangent { Vector x; bool flip; };
struct Transform { float x,y,z,pitch,yaw,roll,sx,sy,sz; };
static_assert(sizeof(Transform)==36 && sizeof(Surface::Vertex)==48);
static_assert(sizeof(Vector)==24 && sizeof(UV)==16 && sizeof(Tangent)==32);

template<class T> std::vector<T> records(const std::vector<uint8_t>& bytes) {
    if (bytes.empty() || bytes.size()%sizeof(T)) throw std::runtime_error("Invalid record size");
    std::vector<T> result(bytes.size()/sizeof(T));
    std::memcpy(result.data(),bytes.data(),bytes.size());
    return result;
}

// Each instance in a batch has the same source section, material, shadow and
// collision settings. Positions are relative to the batch's actor origin.
struct Batch {
    std::vector<Vector> positions,normals;
    std::vector<UV> uvs;
    std::vector<Tangent> tangents;
    std::vector<int32_t> triangles;

    Batch(std::span<const Surface::Vertex> vertices,std::span<const uint32_t> indices,
          std::span<const Transform> transforms) {
        const auto n=vertices.size()*transforms.size();
        const auto k=indices.size()*transforms.size();
        if (!n || !k || n>524288 || k>4194304 || indices.size()%3 ||
            std::ranges::any_of(indices,[&](auto i){return i>=vertices.size();}))
            throw std::runtime_error("Invalid section");
        positions.reserve(n);
        normals.reserve(n);
        uvs.reserve(n);
        tangents.reserve(n);
        triangles.reserve(k);
        for (const auto& t:transforms) {
            constexpr double rad=std::numbers::pi/180;
            const double sx=t.sx,sy=t.sy,sz=t.sz;
            if (!sx || !sy || !sz) throw std::runtime_error("Zero scale");
            const bool mirror=sx*sy*sz<0;
            const double cp=cos(rad*t.pitch),sp=sin(rad*t.pitch);
            const double cy=cos(rad*t.yaw),syaw=sin(rad*t.yaw);
            const double cr=cos(rad*t.roll),sr=sin(rad*t.roll);
            auto rotate=[&](double x,double y,double z) {
                const auto f=cp*x+sp*(sr*y-cr*z),h=cr*y+sr*z;
                return Vector{cy*f-syaw*h,syaw*f+cy*h,sp*x+cp*(cr*z-sr*y)};
            };
            auto unit=[&](double x,double y,double z) {
                const auto len=std::max(1e-8,sqrt(x*x+y*y+z*z));
                return rotate(x/len,y/len,z/len);
            };
            const auto base=static_cast<int32_t>(positions.size());
            for (const auto& v:vertices) {
                const auto p=rotate(v.x*sx,v.y*sy,v.z*sz);
                positions.push_back({p.x+t.x,p.y+t.y,p.z+t.z});
                normals.push_back(unit(v.nx/sx,v.ny/sy,v.nz/sz));
                tangents.push_back({unit(v.tx*sx,v.ty*sy,v.tz*sz),(v.handedness<0)!=mirror});
                uvs.push_back({v.u,v.v});
            }
            for (size_t j=0;j<indices.size();j+=3) {
                triangles.push_back(base+static_cast<int32_t>(indices[j]));
                triangles.push_back(base+static_cast<int32_t>(indices[j+(mirror?2:1)]));
                triangles.push_back(base+static_cast<int32_t>(indices[j+(mirror?1:2)]));
            }
        }
    }
};
}
