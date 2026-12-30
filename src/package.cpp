#include "package.hpp"
#include <algorithm>
#include <limits>

namespace bg {
namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid or unsupported UE4.27 package layout");
}
Bytes take(Bytes b, size_t& p, size_t n) {
    require(p <= b.size() && n <= b.size()-p);
    auto part = b.subspan(p,n);
    p += n;
    return part;
}
std::vector<uint8_t> file(const Pak& pak, const std::string& name) {
    for (const auto& e : pak.files()) if (e.path == name) {
        require(e.size < 256*1024*1024);
        return pak.read(e);
    }
    throw std::runtime_error("Missing asset: " + name);
}
}

Package::Package(const Pak& pak, const std::string& path) {
    const auto head = file(pak,path);
    const Bytes h(head);
    require(read<uint32_t>(h)==0x9e2a83c1 && read<int32_t>(h,4)==-7 &&
            read<int32_t>(h,20)==0 && read<uint32_t>(h,24)==h.size());
    // The supplied cook uses the "None" folder name and tagged property serialization.
    require(read<uint32_t>(h,28)==5 && !(read<uint32_t>(h,37)&0x2000));
    const auto nn=read<uint32_t>(h,41), ne=read<uint32_t>(h,57), ni=read<uint32_t>(h,65);
    size_t pos=read<uint32_t>(h,45), ep=read<uint32_t>(h,61), ip=read<uint32_t>(h,69);
    require(nn<1000000 && ne<1000000 && ni<1000000 &&
            ip+28ULL*ni==ep && ep+104ULL*ne==read<uint32_t>(h,73) && ep+104ULL*ne<=h.size());
    payload=file(pak,path.substr(0,path.rfind('.'))+".uexp");
    for (uint32_t i=0;i<nn;i++) {
        const int32_t n=read<int32_t>(take(h,pos,4));
        require(n>0 && n<65536);
        auto str=take(h,pos,n);
        require(!str.back());
        names.emplace_back(reinterpret_cast<const char*>(str.data()),n-1);
        take(h,pos,4); // FName hashes
    }
    require(pos<=ip);
    for (uint32_t i=0;i<ni;i++) {
        auto p=take(h,ip,28);
        imports.push_back({fname(p.subspan(20)),0,read<int32_t>(p,16),0,0});
    }
    for (uint32_t i=0;i<ne;i++) {
        auto p=take(h,ep,104);
        const auto size=read<uint64_t>(p,28), start=read<uint64_t>(p,36);
        require(start>=h.size() && start<=h.size()+payload.size() && size<=payload.size()-(start-h.size()));
        exports.push_back({fname(p.subspan(16)),read<int32_t>(p),read<int32_t>(p,12),
            start-h.size(),size});
    }
}

const Package::Object& Package::get(int32_t i) const {
    if (i>0) return exports.at(i-1);
    if (i<0) return imports.at(-(i+1));
    throw std::runtime_error("Null package object");
}
std::string Package::object(int32_t i) const { return i ? get(i).name : "None"; }
std::string Package::type(int32_t i) const { return object(get(i).cls); }
int32_t Package::outer(int32_t i) const { return get(i).parent; }
Bytes Package::serial(int32_t i) const {
    const auto& e=get(i);
    return Bytes(payload).subspan(e.start,e.length);
}
int32_t Package::find(const std::string& name) const {
    for (size_t i=0;i<count();++i)
        if (exports[i].name==name) return static_cast<int32_t>(i+1);
    throw std::runtime_error("Missing export " + name);
}
std::string Package::fname(Bytes d) const {
    const auto suffix=read<uint32_t>(d,4);
    const auto& base=names.at(read<uint32_t>(d));
    return suffix ? base+"_"+std::to_string(suffix-1) : base;
}

std::vector<Prop> Package::tags(Bytes data,size_t& p) const {
    std::vector<Prop> props;
    auto name=[&]() { return fname(take(data,p,8)); };
    for (;;) {
        auto key=name();
        if (key=="None") return props;
        auto t=name();
        const auto size=read<uint32_t>(take(data,p,8)); // size + static array index
        std::string extra;
        if (t=="StructProperty") {
            extra=name();
            take(data,p,16);
        } else if (t=="BoolProperty") extra=take(data,p,1)[0]?"true":"false";
        else if (t=="ByteProperty" || t=="EnumProperty" || t=="SetProperty" || t=="ArrayProperty")
            extra=name();
        else if (t=="MapProperty") {
            extra=name();
            extra+=":"+name();
        }
        if (take(data,p,1)[0]) take(data,p,16);
        require(props.size()<65536);
        props.push_back({key,t,extra,take(data,p,size)});
    }
}
std::vector<Prop> Package::properties(int32_t index,size_t* end) const {
    size_t pos=0;
    auto fields=tags(serial(index),pos);
    if (end) *end=pos;
    return fields;
}
}
