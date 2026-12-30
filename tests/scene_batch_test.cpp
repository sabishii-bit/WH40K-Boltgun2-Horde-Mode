#include "scene_batch.hpp"
#include <iostream>

int main() try {
    using namespace bg::scene;
    auto check=[](bool ok) { if (!ok) throw std::runtime_error("Batch regression"); };
    const std::vector<uint8_t> expected{0,1,255,0};
    check(unpack("\1\1\1\2\xff\1\1")==expected);
    const bg::Surface::Vertex vertices[]={{1,2,3,1,0,0,0,1,0,1,0,1},
        {1,3,3,1,0,0,1,1,0,1,0,-1},{1,2,4,1,0,0,0,0,0,1,0,1}};
    const uint32_t indices[]={0,1,2};
    const Transform transforms[]={{0,0,0,0,0,0,1,1,1},{1,2,3,0,90,0,-2,3,4}};
    Batch b(vertices,indices,transforms);
    check(b.positions.size()==6 && b.uvs.size()==6 && b.normals.size()==6 && b.tangents.size()==6);
    check(b.triangles==std::vector<int32_t>{0,1,2,3,5,4});
    check(std::abs(b.positions[3].x+5)<1e-8 && std::abs(b.positions[3].y)<1e-8 && b.positions[3].z==15);
    check(b.normals[3].y==-1 && b.tangents[3].x.x==-1 && b.uvs[3].v==1);
    check(!b.tangents[0].flip && b.tangents[3].flip && !b.tangents[4].flip);
    auto invalid=[&](auto fn) {
        try { fn(); } catch (const std::runtime_error&) { return; }
        check(false);
    };
    invalid([]{unpack("abc\1");});
    invalid([]{unpack("\1\3");});
    invalid([]{records<Transform>({0,1});});
    invalid([&]{uint32_t bad[]={0,1,3}; Batch m(vertices,bad,transforms);});
    invalid([&]{Transform bad{}; Batch m(vertices,indices,{&bad,1});});
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
