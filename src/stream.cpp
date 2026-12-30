#include "stream.hpp"
#include "config_paths.hpp"
#include "animation.hpp"
#include "surfaces.hpp"
#include "materials.hpp"
#include "png.hpp"
#include "package.hpp"
#include "navigation.hpp"
#include "stingers.hpp"
#include <bit>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <windows.h>

namespace bg {
namespace {
void send(const void* buffer,size_t n) {
    if (std::fwrite(buffer,1,n,stdout)!=n) throw std::runtime_error("Closed scene pipe");
}
void word(uint32_t n) { send(&n,4); }
void text(const std::string& s) {
    if (s.empty() || s.size()>4096) throw std::runtime_error("Invalid Horde text");
    word(static_cast<uint32_t>(s.size()));
    send(s.data(),s.size());
}

// Read default English strings only while the level is running. Do not write
// localized material to a generated script or cache it in a separate file.
std::map<std::string,std::string> messages(const Pak& pak) {
    std::map<std::string,std::string> result;
    for (std::string table:{"UI_StringTable","VO_StringTable"}) {
        Package strings(pak,"Boltgun/Content/Localization/StringTables/"+table+".uasset");
        const auto data=strings.serial(strings.find(table));
        size_t at=12; // None tag, no object GUID
        auto string=[&]() -> std::string {
            const auto length=read<int32_t>(data,at);
            at+=4;
            if (!length) return {};
            if (length < -65536 || length>65536) throw std::runtime_error("Invalid string size");
            size_t bytes=length<0 ? -2*length : length;
            if (bytes>data.size()-at) throw std::runtime_error("Truncated string table");
            const auto* start=data.data()+at;
            at+=bytes;
            if (start[bytes-1]) throw std::runtime_error("Invalid string terminator");
            if (length>0) return std::string(reinterpret_cast<const char*>(start),bytes-1);
            std::wstring wide(-length,0);
            std::memcpy(wide.data(),start,bytes);
            if (wide.back()) throw std::runtime_error("Invalid wide string terminator");
            std::string utf8(bytes*2,0);
            const auto size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),-length,
                                                 utf8.data(),static_cast<int>(utf8.size()),nullptr,nullptr);
            if (!size) throw std::runtime_error("Invalid UTF-16 string");
            utf8.resize(size-1);
            return utf8;
        };
        if (string()!=table) throw std::runtime_error("Unexpected text namespace");
        const auto count=read<uint32_t>(data,at);
        at+=4;
        if (count>10000) throw std::runtime_error("Oversized text table");
        for (uint32_t i=0;i<count;++i) {
            auto key=string(),value=string();
            if (key.starts_with("HordeMode_") || key.starts_with("HORDEMODE_") || key=="SECRET_DISCOVERED")
                result.emplace(key,value);
        }
    }
    return result;
}
}
// Service one local, in-memory request from the mod. Never write source packages
// or derived render buffers to the mod directory.
int stream_arena(std::string_view mode, unsigned long client) {
    const auto out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(out)!=FILE_TYPE_PIPE)
        throw std::runtime_error("The scene stream requires a pipe from BoltgunHorde.");
    if (client) {
        const auto deadline=GetTickCount64()+10000;
        for (;;) {
            if (ConnectNamedPipe(out,nullptr) || GetLastError()==ERROR_PIPE_CONNECTED) break;
            if (GetLastError()!=ERROR_PIPE_LISTENING || GetTickCount64()>deadline)
                throw std::runtime_error("Horde pipe connection failed");
            Sleep(5);
        }
        ULONG pid=0;
        DWORD blocking=PIPE_WAIT;
        if (!GetNamedPipeClientProcessId(out,&pid) || pid!=client ||
            !SetNamedPipeHandleState(out,&blocking,nullptr,nullptr))
            throw std::runtime_error("Invalid Horde pipe peer");
    }
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) throw std::runtime_error("Binary pipe unavailable");
    wchar_t module[32768];
    const auto n=GetModuleFileNameW(nullptr,module,32768);
    if (!n || n>=32768) throw std::runtime_error("No module path");
    std::ifstream config(std::filesystem::path(module).parent_path()/"source.ini");
    std::string archive;
    if (!std::getline(config,archive))
        throw std::runtime_error("Missing source.ini next to BoltgunMount.exe");
    const auto pakpath=configPath(archive);
    if (!pakpath.is_absolute()) throw std::runtime_error("Expected an absolute Boltgun archive path in source.ini");
    Pak pak(pakpath);
    if (mode=="effects") {
        extern int serve_effects(HANDLE,const std::array<std::vector<uint8_t>,3>&);
        return serve_effects(out,stingers(pak,pakpath));
    }
    if (mode=="card") {
        const auto labels=messages(pak);
        const auto image=png(read_texture(pak,"Boltgun/Content/UserInterface/Assets/20_Level_Loading/"
            "LevelImages/New_021122/DLC/T_UI_Horde_1_LevelLoading.uasset"),false);
        word(0x31434742);
        for (auto key:{"HordeMode_HordeMode","HordeMode_Level1","HordeMode_Description"})
            text(labels.at(key));
        word(static_cast<uint32_t>(image.size()));
        send(image.data(),image.size());
        return std::fflush(stdout) ? 1 : 0;
    }
    const auto objects=placements(pak);
    std::map<std::string,std::vector<Placement>> groups;
    for (const auto& p:objects) if (p.kind=="mesh") groups[p.name].push_back(p);
    const auto render=surfaces(pak,objects);
    if (render.size()!=groups.size()) throw std::runtime_error("Incomplete source mesh coverage");
    auto mapping=materials(pak,objects);
    // The three live switches each provide a stand and an interactive face.
    // Keep their source geometry in navigation, omit only the render copies.
    for (const auto* key:{"SM_KeyControlBase_3","SM_KeyControlPlane_1"}) {
        if (groups.at(key).size()!=3 || mapping.erase(key)!=1)
            throw std::runtime_error("Unexpected key console layout");
    }
    std::map<std::string,uint32_t> ids;
    for (auto& [key,path]:mapping) ids.emplace(path,0);
    const auto labels=messages(pak);
    word(0x344d4742);
    word(static_cast<uint32_t>(labels.size()));
    for (const auto& [key,value]:labels) { text(key); text(value); }
    const std::string ui="Boltgun/Content/UserInterface/_DLC/";
    const std::string timer=ui+"HordeModeCountdowns/Middle_Small/T_HUD_UI_HordeCountdown_MS_";
    const std::string stats=ui+"HordeModeStatsUI/T_HUD_UI_HordeStats";
    auto image=[&](const std::string& path) {
        const auto bytes=png(read_texture(pak,path+".uasset"),true);
        word(static_cast<uint32_t>(bytes.size()));
        send(bytes.data(),bytes.size());
    };
    for (auto key:{"Backing","Frame_TOP","Frame_BOTTOM"}) image(stats+key);
    for (auto key:{"Plate","BossPlate","BloodFrame","01","02","03","04","05"}) image(timer+key);
    word(static_cast<uint32_t>(mapping.size()));
    word(static_cast<uint32_t>(ids.size()));
    uint32_t id=0;
    for (auto& [path,tex]:ids) {
        tex=++id;
        auto bytes=png(read_texture(pak,path));
        word(static_cast<uint32_t>(bytes.size()));
        send(bytes.data(),bytes.size());
    }
    for (auto& [name,s]:render) {
        if (!mapping.contains(name)) continue; // Occluders and light shafts are not solids.
        const auto& group=groups.at(name);
        word(collidable(name));
        word(ids.at(mapping.at(name)));
        word(static_cast<uint32_t>(s.vertices.size()));
        word(static_cast<uint32_t>(s.indices.size()));
        word(static_cast<uint32_t>(group.size()));
        static_assert(sizeof(Surface::Vertex)==8*sizeof(float));
        send(s.vertices.data(),s.vertices.size()*sizeof(Surface::Vertex));
        send(s.indices.data(),s.indices.size()*sizeof(uint32_t));
        for (const auto& p:group) {
            const float placement[]={p.x,p.y,p.z,p.pitch,p.yaw,p.roll,p.sx,p.sy,p.sz};
            send(placement,sizeof(placement));
            word(p.door);
            if (p.door) send(p.end.data(),6*sizeof(float));
        }
    }
    // Directional frame references are shared across several spell sequences.
    // Transport each local texture once. Do not cache decoded game art on disk.
    const auto art=boss_art(pak);
    const float dimensions[]{art.size,art.height,art.radius,art.health,art.speed};
    send(dimensions,sizeof(dimensions));
    word(art.toughness);
    word(static_cast<uint32_t>(art.sequences.size()));
    for (const auto& [name,frames]:art.sequences) {
        text(name);
        word(static_cast<uint32_t>(frames.size()));
        for (const auto& frame:frames) {
            send(&frame.seconds,sizeof(frame.seconds));
            word(static_cast<uint32_t>(frame.directions.size()));
            for (auto view:frame.directions) word(view);
        }
    }
    word(static_cast<uint32_t>(art.textures.size()));
    for (auto& [path,index]:art.textures) {
        word(index);
        const auto data=read_texture(pak,path);
        if (data.width!=256 || data.height!=256) throw std::runtime_error("Unexpected sprite size "+path);
        const auto encoded=png(data,true);
        word(static_cast<uint32_t>(encoded.size()));
        send(encoded.data(),encoded.size());
    }
    return std::fflush(stdout) ? 1 : 0;
}
}
