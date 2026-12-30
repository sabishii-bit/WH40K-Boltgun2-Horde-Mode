#include "bounce.hpp"
#include "package.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace bg {
namespace {
using Guid=std::array<uint8_t,16>;
using RGB=std::array<float,3>;
constexpr char buildPath[]="Boltgun/Content/Maps/_DLC/Horde/Horde_1_BuiltData";

void check(bool ok) {
    if (!ok) throw std::runtime_error("Unsupported Horde lightmap data");
}

Guid guid(Bytes bytes,size_t at) {
    check(at<=bytes.size() && bytes.size()-at>=16);
    Guid result;
    std::memcpy(result.data(),bytes.data()+at,result.size());
    return result;
}

struct Atlas {
    Bytes texture;
    uint32_t width,height;
};

// Mip zero is a separate DXT5 payload. Each atlas has two stacked planes.
Atlas atlas(const Package& built,int32_t id,Bytes bulk) {
    check(id>0 && built.type(id)=="LightMapTexture2D" && built.object(id).starts_with("HQ_"));
    size_t end;
    built.properties(id,&end);
    const auto d=built.serial(id).subspan(end);
    check(d.size()>=96 && built.fname(d.subspan(12))=="PF_DXT5" &&
          read<uint32_t>(d,40)==8 && read<uint32_t>(d,64)==0x10501);
    const auto w=read<uint32_t>(d,84),h=read<uint32_t>(d,88);
    const auto offset=read<uint64_t>(d,76);
    check(w>=4 && h>=8 && w<=4096 && h<=4096 && w%4==0 && h%8==0 &&
          read<uint32_t>(d,72)==w*h && offset<=bulk.size() && w*h<=bulk.size()-offset);
    return {bulk.subspan(size_t(offset),w*h),w,h};
}

struct Mapping {
    Atlas atlas;
    Bytes coefficients,instances;
};

// FMeshMapBuildData by component GUID. This cook has a 2D lightmap per
// entry, no shadow map and a 16-byte light/shadow bias per ISM instance.
std::map<Guid,Mapping> registry(const Package& built,Bytes bulk) {
    const auto id=built.find("Horde_1_BuiltData");
    size_t end;
    built.properties(id,&end);
    const auto d=built.serial(id).subspan(end);
    const auto count=read<uint32_t>(d,6);
    check(count>0 && count<=16384);
    std::map<int32_t,Atlas> pages;
    std::map<Guid,Mapping> result;
    size_t p=10;
    for (uint32_t i=0;i<count;++i) {
        const auto key=guid(d,p);
        check(read<uint32_t>(d,p+16)==2);
        const size_t start=p+24+16ull*read<uint32_t>(d,p+20);
        const auto page=read<int32_t>(d,start);
        if (!pages.contains(page)) pages.emplace(page,atlas(built,page,bulk));
        check(read<uint32_t>(d,start+200)==0);
        const size_t array=start+208+16ull*read<uint32_t>(d,start+204);
        check(read<uint32_t>(d,array)==16);
        const size_t n=16ull*read<uint32_t>(d,array+4);
        p=array+8+n;
        check(p<=d.size());
        check(result.emplace(key,Mapping{pages.at(page),d.subspan(start+16,144),
                                          d.subspan(array+8,n)}).second);
    }
    return result;
}

// Read a single BC3 texel. The HQ first coefficient stores square-root
// chroma in RGB and scaled log luminance in alpha. We deliberately omit
// the directional plane and its sub-byte correction for this estimate.
RGB sample(const Mapping& m,float u,float v) {
    const auto& page=m.atlas;
    const auto x=std::min(uint32_t(u*page.width),page.width-1);
    const auto y=std::min(uint32_t(v*(page.height/2)),page.height/2-1);
    const auto block=page.texture.subspan(16ull*((y/4)*(page.width/4)+x/4),16);
    const auto k=(y%4)*4+x%4;
    const auto a=unsigned((read<uint64_t>(block)>>(16+3*k))&7);
    const unsigned n=block[0]>block[1] ? 7 : 5;
    const auto alpha=a<2 ? float(block[a]) : a>n ? (a==6 ? 0.f : 255.f)
        : float((n+1-a)*block[0]+(a-1)*block[1])/n;
    const auto c=m.coefficients;
    const auto lum=std::max(0.f,std::exp2(alpha/255*read<float>(c,12)+read<float>(c,28))-.01858136f);
    const auto first=read<uint16_t>(block,8),second=read<uint16_t>(block,10);
    constexpr float weight[]={0,1,1.f/3,2.f/3};
    const auto t=weight[(read<uint32_t>(block,12)>>(2*k))&3];
    RGB result{};
    constexpr unsigned shifts[]={11,5,0},masks[]={31,63,31};
    for (size_t i=0;i<3;++i) {
        const auto a0=(first>>shifts[i])&masks[i],a1=(second>>shifts[i])&masks[i];
        const auto channel=(a0*(1-t)+a1*t)/masks[i];
        result[i]=std::max(0.f,lum*(channel*channel*read<float>(c,4*i)+read<float>(c,16+4*i)));
        check(result[i]<=65536.f);
    }
    return result;
}

RGB estimate(const Mapping& m,size_t index) {
    const auto c=m.coefficients;
    const auto scaleX=read<float>(c,128),scaleY=read<float>(c,132);
    const auto bias=m.instances.empty() ? c.subspan(136) : m.instances.subspan(index*16,8);
    const auto x=read<float>(bias),y=read<float>(bias,4);
    if (!(x>=0 && y>=0 && scaleX>0 && scaleY>0 && x+scaleX<=1.001f && y+scaleY<=1.001f))
        return {};
    // A rectangle includes padding and may contain unused chart space. Sample
    // the interior, ignoring empty texels. This is not a per-triangle bake.
    RGB sum{};
    unsigned used=0;
    for (int i=1;i<=7;++i) for (int j=1;j<=7;++j) {
        const auto color=sample(m,x+i*scaleX/8,y+j*scaleY/8);
        if (color[0]+color[1]+color[2]<.0003f) continue;
        for (size_t k=0;k<3;++k) sum[k]+=color[k];
        ++used;
    }
    if (used) for (auto& value:sum) value/=used;
    return sum;
}

struct Zone {
    std::vector<RGB> samples;
    std::vector<const Placement*> anchors;
};

std::string generate(const Pak& pak,const std::vector<Placement>& objects) {
    const auto bulkPath=std::string(buildPath)+".ubulk";
    const auto& files=pak.files();
    const auto file=std::find_if(files.begin(),files.end(),[&](const Entry& e){return e.path==bulkPath;});
    check(file!=files.end() && file->size<=128*1024*1024);
    const auto bulk=pak.read(*file);
    Package built(pak,std::string(buildPath)+".uasset");
    const auto mapping=registry(built,bulk);
    Package map(pak,arenaPath);
    std::vector<const Placement*> meshes;
    std::map<std::array<int,3>,Zone> zones;
    auto cell=[](const Placement& p) {
        return std::array<int,3>{int(std::floor(p.x/2400)),int(std::floor(p.y/2400)),p.z<1200 ? 0:1};
    };
    for (const auto& p:objects) {
        // Inherited chandelier hardware has no corresponding level lightmap.
        if (p.kind=="mesh" && p.inheritedMesh.empty()) meshes.push_back(&p);
        else if (p.kind=="player" || p.kind=="pickup" || p.kind=="spawn")
            zones[cell(p)].anchors.push_back(&p);
    }
    size_t next=0;
    // Match the original placement order, including unlit and moving objects.
    for (int32_t id=1;size_t(id)<=map.count();++id) {
        const auto kind=map.type(id);
        const bool instances=kind=="InstancedStaticMeshComponent" || kind=="HierarchicalInstancedStaticMeshComponent";
        if (!instances && kind!="StaticMeshComponent") continue;
        const auto owner=map.outer(id);
        if (!instances && owner>0 && map.type(owner)=="BP_Activatable_Door_C" && map.object(id)=="<EndPoint>") continue;
        size_t end;
        int32_t ref=0;
        for (const auto& f:map.properties(id,&end)) if (f.name=="StaticMesh") ref=read<int32_t>(f.data);
        if (!ref) continue;
        const auto name=map.object(ref);
        const auto d=map.serial(id).subspan(end);
        const auto lods=read<uint32_t>(d,4);
        const auto count=instances ? read<uint32_t>(d,16+18ull*lods) : 1;
        check(count<=meshes.size()-next);
        const auto it=lods ? mapping.find(guid(d,10)) : mapping.end();
        if (it!=mapping.end()) check(it->second.instances.empty() || it->second.instances.size()==count*16ull);
        for (size_t i=0;i<count;++i) {
            const auto& pos=*meshes[next++];
            check(pos.name==name);
            if (it==mapping.end() || pos.door || pos.z< -400 || pos.z>3500 ||
                pos.x<1200 || pos.x>22800 || pos.y< -10500 || pos.y>7000) continue;
            const auto rgb=estimate(it->second,i);
            if (rgb[0]+rgb[1]+rgb[2]>0) zones[cell(pos)].samples.push_back(rgb);
        }
    }
    check(next==meshes.size());
    std::ostringstream result;
    size_t count=0;
    for (auto& [key,z]:zones) {
        auto& samples=z.samples;
        if (samples.size()<4 || z.anchors.empty()) continue;
        const auto x=key[0]*2400+1200,y=key[1]*2400+1200;
        auto dist=[&](const Placement* p) {return std::hypot(p->x-x,p->y-y);};
        const auto a=*std::min_element(z.anchors.begin(),z.anchors.end(),
                                        [&](auto l,auto r){return dist(l)<dist(r);});
        // Reject bright direct-light outliers before estimating diffuse fill.
        auto luma=[](RGB c){return c[0]*.2126f+c[1]*.7152f+c[2]*.0722f;};
        std::sort(samples.begin(),samples.end(),[&](RGB l,RGB r){return luma(l)<luma(r);});
        const auto trim=samples.size()/5;
        RGB rgb{};
        for (auto j=trim;j<samples.size()-trim;++j)
            for (size_t k=0;k<3;++k) rgb[k]+=samples[j][k];
        for (auto& value:rgb) value/=float(samples.size()-trim*2);
        result<<"{x="<<a->x<<",y="<<a->y<<",z="<<a->z+320
              <<",r="<<rgb[0]<<",g="<<rgb[1]<<",b="<<rgb[2]<<",n="<<samples.size()<<"},\n";
        if (++count>=96) break;
    }
    return result.str();
}
}

void write_bounce(std::ostream& out,const Pak& pak,const std::vector<Placement>& objects) {
    std::string rows;
    try {
        rows=generate(pak,objects);
    } catch (const std::runtime_error&) {
        // Optional atlas layout is unsupported. Preserve the direct light rig.
    } catch (const std::out_of_range&) {
        // A cooked texture or name reference did not resolve in this build.
    }
    out<<"arena.bounce={\n"<<rows<<"}\n";
}
}
