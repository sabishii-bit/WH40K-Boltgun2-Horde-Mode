#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "steam_paths.hpp"
#include <cstring>
#include <cwchar>
#include <fstream>
#include <limits>
#include <string>

namespace fs=std::filesystem;
namespace {
using Paths=std::vector<fs::path>;
using Keys=std::vector<std::string>;

// Steam writes quoted UTF-8 key/value pairs and nested blocks. Only inspect
// keys at their expected depth, e.g. "apps" also contains numeric keys.
bool quoted(std::istream& in,std::string& s) {
    if (in.get()!='"') return false;
    s.clear();
    for (char c;in.get(c);) {
        if (c=='"') return true;
        if (c=='\0') return false;
        if (c=='\\' && (in.peek()=='\\' || in.peek()=='"')) in.get(c);
        s+=c;
    }
    return false;
}

template<class Visit> void readFields(const fs::path& file,Visit visit) {
    std::error_code ec;
    if (fs::file_size(file,ec)>8*1024*1024 || ec) return;
    std::ifstream in(file,std::ios::binary);
    if (in.peek()==0xef) in.ignore(3); // UTF-8 BOM
    Keys scope;
    std::string key,value;
    while (in>>std::ws) {
        if (in.peek()=='/') {
            if (in.get()!='/' || in.get()!='/') return;
            in.ignore(std::numeric_limits<std::streamsize>::max(),'\n');
        } else if (in.peek()=='}') {
            if (scope.empty()) return;
            in.get();
            scope.pop_back();
        } else {
            if (!quoted(in,key)) return;
            in>>std::ws;
            if (in.peek()=='{') {
                if (scope.size()>=32) return;
                in.get();
                scope.push_back(key);
            } else {
                if (!quoted(in,value)) return;
                visit(scope,key,value);
            }
        }
    }
}

bool wine() {
    static const bool detected=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")!=nullptr;
    return detected;
}

std::wstring utf8(const std::string& text) {
    if (text.size()>32767*4) return {};
    const auto length=static_cast<int>(text.size());
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),length,nullptr,0);
    if (!size || size>32767) return {};
    std::wstring result(size,L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),length,result.data(),size);
    return result;
}

void addDirectory(Paths& paths,fs::path dir) {
    if (wine() && dir.native().starts_with(L"/")) dir=L"Z:"+dir.native();
    if (!dir.is_absolute() || dir.root_name().native().size()!=2) return;
    dir=dir.lexically_normal().make_preferred();
    auto normalized=dir.native();
    if (normalized[0]>=L'a' && normalized[0]<=L'z') normalized[0]-=L'a'-L'A';
    dir=normalized;
    std::error_code ec;
    if (!fs::is_directory(dir,ec)) return;
    for (const auto& old:paths)
        if (!_wcsicmp(dir.c_str(),old.c_str()) || fs::equivalent(dir,old,ec)) return;
    paths.push_back(dir);
}

void addLibraries(Paths& libraries,const fs::path& file) {
    auto numeric=[](const std::string& s) {
        return !s.empty() && s.find_first_not_of("0123456789")==std::string::npos;
    };
    readFields(file,[&](const Keys& scope,const std::string& key,const std::string& value) {
        if (scope.empty() || _stricmp(scope.front().c_str(),"libraryfolders")) return;
        if ((scope.size()==1 && numeric(key)) ||
            (scope.size()==2 && numeric(scope[1]) && key=="path"))
            addDirectory(libraries,utf8(value));
    });
}

fs::path gameDirectory(const fs::path& apps,const std::string& id,const char* fallback) {
    const auto file=apps/("appmanifest_"+id+".acf");
    std::string app,dir;
    readFields(file,[&](const Keys& scope,const std::string& key,const std::string& value) {
        if (scope.size()!=1 || _stricmp(scope.front().c_str(),"AppState")) return;
        if (key=="appid") app=value;
        if (key=="installdir") dir=value;
    });
    // Missing manifests are common in copied libraries. Only use a manifest
    // name if it is a single folder under steamapps/common.
    const auto name=utf8(dir);
    if (app==id && !name.empty() && name.find_first_of(L"/\\:")==std::wstring::npos &&
        name!=L".." && name!=L".") return apps/"common"/name;
    return apps/"common"/fallback;
}

std::wstring environment(const wchar_t* name) {
    std::wstring value(32768,L'\0');
    const auto n=GetEnvironmentVariableW(name,value.data(),static_cast<DWORD>(value.size()));
    if (!n || n>=value.size()) return {};
    value.resize(n);
    return value;
}
}

namespace bg {
SteamPaths scanSteamLibraries(const Paths& steamRoots) {
    Paths libraries;
    for (const auto& root:steamRoots) addDirectory(libraries,root);
    const auto clients=libraries;
    for (const auto& client:clients) {
        addLibraries(libraries,client/"steamapps/libraryfolders.vdf");
        addLibraries(libraries,client/"config/libraryfolders.vdf");
    }
    SteamPaths games;
    for (const auto& library:libraries) {
        const auto apps=library/"steamapps";
        const auto source=gameDirectory(apps,"2005010","Boltgun");
        const auto target=gameDirectory(apps,"3115160","Boltgun2");
        std::error_code ec;
        if (fs::is_regular_file(source/"Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak",ec))
            addDirectory(games.sources,source);
        if (fs::is_regular_file(target/"Boltgun2.exe",ec) &&
            fs::is_regular_file(target/"Boltgun2/Binaries/Win64/Boltgun2-Win64-Shipping.exe",ec))
            addDirectory(games.targets,target);
    }
    return games;
}

SteamPaths findSteamGames() {
    Paths roots;
    auto registry=[&](HKEY hive,const wchar_t* value,REGSAM view) {
        HKEY key{};
        if (RegOpenKeyExW(hive,L"Software\\Valve\\Steam",0,KEY_QUERY_VALUE|view,&key)!=ERROR_SUCCESS) return;
        wchar_t path[32768]{};
        DWORD bytes=sizeof(path);
        auto status=RegGetValueW(key,nullptr,value,RRF_RT_REG_SZ,nullptr,path,&bytes);
        RegCloseKey(key);
        if (status==ERROR_SUCCESS) roots.emplace_back(path);
    };
    registry(HKEY_CURRENT_USER,L"SteamPath",0);
    registry(HKEY_LOCAL_MACHINE,L"InstallPath",KEY_WOW64_32KEY);
    registry(HKEY_LOCAL_MACHINE,L"InstallPath",KEY_WOW64_64KEY);
    for (auto key:{L"ProgramFiles(x86)",L"ProgramFiles"})
        roots.push_back(fs::path(environment(key))/"Steam");
    if (wine()) {
        roots.emplace_back(environment(L"STEAM_COMPAT_CLIENT_INSTALL_PATH"));
        const auto home=fs::path(environment(L"HOME"));
        for (auto sub:{".local/share/Steam",".steam/steam",".var/app/com.valvesoftware.Steam/.local/share/Steam"})
            roots.push_back(home/sub);
    }
    return scanSteamLibraries(roots);
}
}
