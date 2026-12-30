#include "stingers.hpp"
#include "package.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace bg {
namespace {
using Wave = std::vector<uint8_t>;
constexpr unsigned rate=44100, channels=2, frameBytes=channels*2;

void check(bool valid) {
    if (!valid) throw std::runtime_error("Invalid Horde UI SoundWave or Vorbis stream");
}

class Library {
    HMODULE handle;
public:
    explicit Library(const std::filesystem::path& path)
        : handle(LoadLibraryExW(path.c_str(),nullptr,
                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (!handle) {
            const auto err=GetLastError();
            throw std::runtime_error("Cannot load "+path.filename().string()+", Windows error "+std::to_string(err));
        }
    }
    ~Library() { FreeLibrary(handle); }
    Library(const Library&)=delete;
    Library& operator=(const Library&)=delete;
    template<class Fn> Fn symbol(const char* name) const {
        const auto fn=GetProcAddress(handle,name);
        if (!fn) throw std::runtime_error(std::string("Missing Vorbis function ")+name);
        return std::bit_cast<Fn>(fn);
    }
};

// The shipped Win64 vorbisfile uses 32-bit long and 64-bit ogg_int64_t.
// Let the library read only the embedded Ogg payload, never the surrounding
// package. All callbacks are synchronous and do not throw across the DLL.
struct Cursor {
    Bytes data;
    size_t pos=0;
    static size_t copy(void* out,size_t size,size_t count,void* source) noexcept {
        auto& s=*static_cast<Cursor*>(source);
        if (!size || !out) return 0;
        const auto n=std::min(count,(s.data.size()-s.pos)/size);
        std::memcpy(out,s.data.data()+s.pos,n*size);
        s.pos+=n*size;
        return n;
    }
    static int seek(void* source,int64_t offset,int origin) noexcept {
        auto& s=*static_cast<Cursor*>(source);
        int64_t at=0;
        if (origin==SEEK_CUR) at=static_cast<int64_t>(s.pos);
        else if (origin==SEEK_END) at=static_cast<int64_t>(s.data.size());
        else if (origin!=SEEK_SET) return -1;
        if (offset < -at || offset > static_cast<int64_t>(s.data.size())-at) return -1;
        s.pos=static_cast<size_t>(at+offset);
        return 0;
    }
    static long tell(void* source) noexcept {
        return static_cast<long>(static_cast<Cursor*>(source)->pos);
    }
};

struct Callbacks {
    size_t (*read)(void*,size_t,size_t,void*)=Cursor::copy;
    int (*seek)(void*,int64_t,int)=Cursor::seek;
    int (*close)(void*)=nullptr;
    long (*tell)(void*)=Cursor::tell;
};
struct VorbisInfo { int version,channels; long rate; }; // Public vorbis_info prefix

struct Decoder {
    int (*open)(void*,void*,const char*,long,Callbacks);
    int (*clear)(void*);
    long (*streams)(void*);
    const VorbisInfo* (*info)(void*,int);
    int64_t (*frames)(void*,int);
    long (*pcm)(void*,char*,int,int,int,int,int*);

    explicit Decoder(const Library& dll)
        : open(dll.symbol<decltype(open)>("ov_open_callbacks")),
          clear(dll.symbol<decltype(clear)>("ov_clear")),
          streams(dll.symbol<decltype(streams)>("ov_streams")),
          info(dll.symbol<decltype(info)>("ov_info")),
          frames(dll.symbol<decltype(frames)>("ov_pcm_total")),
          pcm(dll.symbol<decltype(pcm)>("ov_read")) {}

    Wave decode(Bytes data,float totalSamples) const {
        Cursor cursor{data};
        // OggVorbis_File is caller-owned. Reserve aligned opaque storage
        // for the shipped x64 library without depending on its private fields.
        alignas(std::max_align_t) std::array<std::byte,16384> storage{};
        auto* file=storage.data();
        check(open(&cursor,file,nullptr,0,{})==0);
        struct Cleanup {
            const Decoder& decoder;
            void* file;
            ~Cleanup() { decoder.clear(file); }
        } cleanup{*this,file};
        check(streams(file)==1);
        const auto* fmt=info(file,0);
        check(fmt && fmt->version==0 && fmt->channels==channels && fmt->rate==rate);
        const auto count=frames(file,0);
        check(count>0 && count<=rate*30 && std::abs(double(totalSamples)-double(count))<2);
        const auto bytes=static_cast<uint32_t>(count)*frameBytes;
        Wave out(44+bytes);
        auto put=[&](size_t at,uint32_t v) { std::memcpy(out.data()+at,&v,sizeof(v)); };
        std::memcpy(out.data(),"RIFF",4);
        put(4,36+bytes);
        std::memcpy(out.data()+8,"WAVEfmt ",8);
        put(16,16);
        put(20,1 | (channels<<16)); // PCM format, channel count
        put(24,rate);
        put(28,rate*frameBytes);
        put(32,frameBytes | (16<<16)); // Block alignment, bits per sample
        std::memcpy(out.data()+36,"data",4);
        put(40,bytes);
        for (size_t at=44;at<out.size();) {
            const int capacity=static_cast<int>(std::min<size_t>(out.size()-at,16384));
            int stream=-1;
            const auto n=pcm(file,reinterpret_cast<char*>(out.data()+at),capacity,0,2,1,&stream);
            check(n>0 && n<=capacity && n%frameBytes==0 && stream==0);
            at+=static_cast<size_t>(n);
        }
        return out;
    }
};

Bytes field(const std::vector<Prop>& props,const std::string& key) {
    for (const auto& p:props) if (p.name==key) return p.data;
    throw std::runtime_error("Missing UI cue field "+key);
}

Wave stinger(const Pak& pak,const Decoder& decoder,const std::string& name) {
    const std::string root="Boltgun/Content/Audio/DLC/Stingers/";
    const std::string wavePath="SourceFiles/"+name;
    const Package cue(pak,root+"SC_"+name+".uasset");
    auto id=cue.find("SC_"+name);
    const auto props=cue.properties(id);
    check(cue.type(id)=="SoundCue" && cue.object(read<int32_t>(field(props,"SoundClassObject")))=="UIHordeMode");
    id=read<int32_t>(field(props,"FirstNode"));
    if (cue.type(id)=="SoundNodeModulator") {
        const auto mod=cue.properties(id);
        auto children=field(mod,"ChildNodes");
        check(read<uint32_t>(children)==1);
        id=read<int32_t>(children,4);
    }
    check(cue.type(id)=="SoundNodeWavePlayer");
    const auto player=cue.properties(id);
    check(cue.fname(field(player,"SoundWaveAssetPtr"))=="/Game/Audio/DLC/Stingers/"+wavePath+"."+name);

    const Package wave(pak,root+wavePath+".uasset");
    id=wave.find(name);
    size_t end=0;
    const auto meta=wave.properties(id,&end);
    check(wave.type(id)=="SoundWave" && read<uint32_t>(field(meta,"NumChannels"))==channels &&
          read<uint32_t>(field(meta,"SampleRate"))==rate);
    const auto tail=wave.serial(id).subspan(end);
    // No object GUID, cooked, one format. The inline bulk record is followed
    // by a 16-byte compressed-data GUID.
    check(tail.size()>=56 && read<uint32_t>(tail)==0 && read<uint32_t>(tail,4)==1 &&
          read<uint32_t>(tail,8)==1 && wave.fname(tail.subspan(12))=="OGG10000-1-1-1-1-1" &&
          read<uint32_t>(tail,20)==0x48);
    const auto size=read<uint32_t>(tail,24);
    check(size>=64 && size<=1024*1024 && size==read<uint32_t>(tail,28) && size==tail.size()-56);
    const auto data=tail.subspan(40,size);
    check(!std::memcmp(data.data(),"OggS",4) && data[4]==0 && data[26]==1 &&
          data[28]==1 && !std::memcmp(data.data()+29,"vorbis",6));
    return decoder.decode(data,read<float>(field(meta,"TotalSamples")));
}
} // namespace

std::array<std::vector<uint8_t>,3> stingers(const Pak& pak,const std::filesystem::path& archive) {
    if (!archive.is_absolute()) throw std::runtime_error("Expected absolute Boltgun PAK path");
    const auto root=archive.parent_path().parent_path().parent_path().parent_path()/
                    "Engine/Binaries/ThirdParty";
    const auto vorbis=root/"Vorbis/Win64/VS2015";
    const Library ogg(root/"Ogg/Win64/VS2015/libogg_64.dll");
    const Library codec(vorbis/"libvorbis_64.dll");
    const Library file(vorbis/"libvorbisfile_64.dll");
    const Decoder decoder(file);
    return {stinger(pak,decoder,"UI_HordeMode_RoundBeginsIn_Countdown"),
            stinger(pak,decoder,"UI_HordeMode_RoundBeginsInBoss_Countdown"),
            stinger(pak,decoder,"UI_HordeMode_Round_Complete")};
}
} // namespace bg
