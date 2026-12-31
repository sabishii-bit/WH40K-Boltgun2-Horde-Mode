#include "stream.hpp"
#include "config_paths.hpp"
#include "animation.hpp"
#include "surfaces.hpp"
#include "materials.hpp"
#include "png.hpp"
#include "package.hpp"
#include "navigation.hpp"
#include "stingers.hpp"
#include <algorithm>
#include <bit>
#include <condition_variable>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <future>
#include <iostream>
#include <map>
#include <mutex>
#include <compare>
#include <string>
#include <thread>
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
            // The Horde results widget uses the shared difficulty names in BP_UIData.
            if (key.starts_with("HordeMode_") || key.starts_with("HORDEMODE_") || key=="SECRET_DISCOVERED" ||
                key=="Difficulty" || key=="Difficulty1" || key=="Difficulty2" || key=="Difficulty3" ||
                key=="DIFFICULTY_NAME_EXTREME")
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
    // BGM5: share images across material variants, and sections across instances.
    // A mesh is still one collision body and one movable door.
    enum class Role { Color, Normal, Mask, Sprite };
    std::map<std::pair<std::string,Role>,uint32_t> images;
    struct Material {
        uint32_t color,normal,mask;
        std::array<float,4> tint,glow;
        float roughness;
        auto operator<=>(const Material&) const = default;
    };
    std::map<Material,uint32_t> bindings;
    auto texture=[&](const std::string& path,Role role) -> uint32_t {
        if (path.empty()) return 0;
        return images.try_emplace({path,role},static_cast<uint32_t>(images.size()+1)).first->second;
    };
    auto material=[&](const MaterialSection& section) {
        auto tint=section.tint;
        for (size_t i=0;i<3;++i) tint[i]*=section.brightness;
        const Material key{texture(section.color,Role::Color),texture(section.normal,Role::Normal),
                           texture(section.mask,Role::Mask),tint,section.glow,section.roughness};
        return bindings.try_emplace(key,static_cast<uint32_t>(bindings.size()+1)).first->second;
    };
    uint32_t batches=0;
    for (const auto& [name,variants]:mapping) for (const auto& batch:variants) {
        ++batches;
        for (const auto& section:batch.sections) material(section);
    }
    const auto labels=messages(pak);
    word(0x354d4742);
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
    word(batches);
    word(static_cast<uint32_t>(images.size()));
    word(static_cast<uint32_t>(bindings.size()));
    // Keep optional boss errors at the tail of the stream so a missing
    // animation cannot prevent the arena from loading.
    ActorArt art;
    std::exception_ptr bossError;
    try { art=boss_art(pak); }
    catch (...) { bossError=std::current_exception(); }
    struct Image {
        const std::string& path;
        Role role;
        uint32_t id;
        std::promise<std::vector<uint8_t>> ready{};
    };
    std::vector<Image> jobs;
    jobs.reserve(images.size()+art.textures.size());
    for (const auto& [key,id]:images) jobs.push_back({key.first,key.second,id});
    for (const auto& [path,id]:art.textures) jobs.push_back({path,Role::Sprite,id});
    std::vector<float> roughness(images.size()+1,1.f);
    auto convert=[&](const Image& job) {
        if (job.role==Role::Sprite) {
            const auto data=read_texture(pak,job.path);
            if (data.width!=256 || data.height!=256) throw std::runtime_error("Unexpected sprite size "+job.path);
            return png(data,true);
        }
        auto pixels=read_texture(pak,job.path,512);
        if (job.role==Role::Mask) {
            // The sequel exposes roughness as a scalar. Preserve the mean
            // of the source surface's roughness channel before repacking.
            uint64_t sum=0;
            for (size_t i=0;i<pixels.rgba.size();i+=4) sum+=pixels.rgba[i];
            roughness[job.id]=static_cast<float>(sum)/(255.f*pixels.width*pixels.height);
        }
        if (job.role!=Role::Color) encode_data_texture(pixels,job.role==Role::Mask);
        return png(pixels);
    };
    // Only the calling thread writes the pipe. Limit lookahead while UE
    // imports large maps, then prepare the bounded 256x256 sprite set during
    // mesh construction. A closed pipe stops and joins even waiting workers.
    std::mutex lock;
    std::condition_variable_any wake;
    size_t next=0,limit=images.empty() ? jobs.size() : 16;
    std::vector<std::jthread> workers;
    const auto threads=std::clamp(std::thread::hardware_concurrency()/2,1u,4u);
    for (unsigned i=0;i<threads;++i) workers.emplace_back([&](std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::unique_lock guard(lock);
            if (!wake.wait(guard,stop,[&]{return next<limit || next==jobs.size();}) ||
                next==jobs.size()) return;
            auto& job=jobs[next++];
            guard.unlock();
            try { job.ready.set_value(convert(job)); }
            catch (...) { job.ready.set_exception(std::current_exception()); return; }
        }
    });
    auto sendImage=[](Image& job) {
        auto bytes=job.ready.get_future().get();
        word(job.id);
        word(static_cast<uint32_t>(bytes.size()));
        send(bytes.data(),bytes.size());
    };
    for (size_t i=0;i<images.size();++i) {
        sendImage(jobs[i]);
        {
            std::lock_guard guard(lock);
            limit=i+1==images.size() ? jobs.size() : limit+1;
        }
        wake.notify_all();
    }
    for (const auto& [m,id]:bindings) {
        word(id); word(m.color); word(m.normal); word(m.mask);
        send(m.tint.data(),sizeof(m.tint));
        send(m.glow.data(),sizeof(m.glow));
        const auto value=std::clamp(roughness.at(m.mask)*m.roughness,0.f,1.f);
        send(&value,sizeof(value));
    }
    for (const auto& [name,variants]:mapping) {
        const auto& s=render.at(name);
        const auto& group=groups.at(name);
        for (const auto& batch:variants) {
            word((collidable(name) ? 1u : 0u) | (batch.castsShadow ? 2u : 0u));
            word(static_cast<uint32_t>(batch.sections.size()));
            word(static_cast<uint32_t>(batch.instances.size()));
            for (const auto& section:batch.sections) {
                // Compact each section. Passing the entire mesh to every
                // CreateMeshSection duplicates vertices and expands bounds.
                std::vector<Surface::Vertex> vertices;
                std::vector<uint32_t> indices;
                std::vector<uint32_t> remap(s.vertices.size(),UINT32_MAX);
                for (uint32_t i=0;i<section.count;++i) {
                    const auto index=s.indices.at(size_t(section.first)+i);
                    auto& local=remap.at(index);
                    if (local==UINT32_MAX) {
                        local=static_cast<uint32_t>(vertices.size());
                        vertices.push_back(s.vertices.at(index));
                    }
                    indices.push_back(local);
                }
                word(material(section));
                word(static_cast<uint32_t>(vertices.size()));
                word(static_cast<uint32_t>(indices.size()));
                static_assert(sizeof(Surface::Vertex)==12*sizeof(float));
                send(vertices.data(),vertices.size()*sizeof(Surface::Vertex));
                send(indices.data(),indices.size()*sizeof(uint32_t));
            }
            for (auto instance:batch.instances) {
                const auto& p=group.at(instance);
                const float placement[]={p.x,p.y,p.z,p.pitch,p.yaw,p.roll,p.sx,p.sy,p.sz};
                send(placement,sizeof(placement));
                word(p.door);
                if (p.door) send(p.end.data(),6*sizeof(float));
            }
        }
    }
    // Directional frame references are shared across several spell sequences.
    // Transport each local texture once. Do not cache decoded game art on disk.
    if (bossError) std::rethrow_exception(bossError);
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
    for (size_t i=images.size();i<jobs.size();++i) sendImage(jobs[i]);
    return std::fflush(stdout) ? 1 : 0;
}
}
