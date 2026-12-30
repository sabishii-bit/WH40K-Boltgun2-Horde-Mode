// One-time, reversible installation. No resident launcher or shell is required.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include "launcher.hpp"
#include "config_paths.hpp"
#include "patcher.hpp"
#include "steam_paths.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs=std::filesystem;
namespace {
constexpr char marker[]="WarhammerBoltgunMount.json";
constexpr char list[]="BoltgunHorde : 1";
constexpr char shipping[]="9C0E3A8604362D33C911A07BE2F64241C76F608D683526B75965C8BB71E661FB";
constexpr char loaderHash[]="1683F2F24E06AF25B309AEF22AE9D01B49C2FA0FD1604F2F83587ADEE4ED18FC";
constexpr char proxyHash[]="E051C3EAC03F01D9DA907E62EDF0CAB5E6C64109B9CD570248D15C85F4CEC06C";
const std::array<std::string,9> names={
    "UE4SS.dll","UE4SS-settings.ini","LICENSE","Mods/shared/UEHelpers/UEHelpers.lua",
    "Mods/BoltgunHorde/Scripts/main.lua","Mods/BoltgunHorde/BoltgunMount.exe",
    "Mods/BoltgunHorde/HordeReader.dll","Mods/BoltgunHorde/source.ini","dwmapi.dll"
};
using Hashes=std::map<std::string,std::string>;

void check(bool ok,const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
void closed() {
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    check(snapshot!=INVALID_HANDLE_VALUE,"Cannot check for a running game.");
    PROCESSENTRY32W p{};
    p.dwSize=sizeof(p);
    bool found=false;
    const bool ok=Process32FirstW(snapshot,&p)!=FALSE;
    if (ok) do {
        if (!_wcsicmp(p.szExeFile,L"Boltgun2.exe") || !_wcsicmp(p.szExeFile,L"Boltgun2-Win64-Shipping.exe")) {
            found=true;
            break;
        }
    } while (Process32NextW(snapshot,&p));
    CloseHandle(snapshot);
    check(ok && !found,"Close Boltgun 2 before applying or restoring the patch.");
}
void regular(const fs::path& p,bool directory=false) {
    const auto bits=GetFileAttributesW(p.c_str());
    check(bits!=INVALID_FILE_ATTRIBUTES && !(bits&FILE_ATTRIBUTE_REPARSE_POINT) &&
          bool(bits&FILE_ATTRIBUTE_DIRECTORY)==directory,"Missing file or unsupported link: "+bg::utf8Path(p.filename()));
}
std::string readText(const fs::path& p) {
    regular(p);
    check(fs::file_size(p)<16777216,"Oversized file "+bg::utf8Path(p.filename()));
    std::ifstream input(p);
    std::ostringstream text;
    text<<input.rdbuf();
    check(!input.bad() && !text.str().empty(),"Cannot read "+bg::utf8Path(p.filename()));
    return text.str();
}
void writeText(const fs::path& p,const std::string& data) {
    std::ofstream out(p);
    out<<data;
    out.close();
    check(bool(out),"Cannot write "+bg::utf8Path(p.filename()));
}
fs::path scratch(const fs::path& bin,const wchar_t* prefix) {
    const auto path=bin/(std::wstring(prefix)+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    check(fs::create_directory(path),"Cannot stage the installation.");
    return path;
}
std::string manifest(const Hashes& hashes) {
    std::ostringstream out;
    out<<"{\"Project\":\"WarhammerBoltgunMount\",\"Revision\":1,\"Files\":{";
    bool first=true;
    for (auto& [name,hash]:hashes) {
        if (!first) out<<",";
        first=false;
        out<<"\"";
        for (char c:name) {
            if (c=='/') out<<"\\\\";
            else out<<c;
        }
        out<<"\":\""<<hash<<"\"";
    }
    out<<"}}\n";
    return out.str();
}
void verifyDlls(const Hashes& h) {
    check(h.at("UE4SS.dll")==loaderHash && h.at("dwmapi.dll")==proxyHash,
          "This patch requires the tested UE4SS build.");
}
Hashes installed(const fs::path& bin) {
    const auto mod=bin/"ue4ss";
    bool present=fs::exists(mod) || fs::exists(bin/"dwmapi.dll");
    for (auto path:{"Mods","UE4SS.dll","UE4SS-settings.ini"})
        check(!fs::exists(bin/path),"A different loader is installed. No files were replaced.");
    if (!present) return {};
    regular(mod,true);
    regular(mod/"Mods",true);
    const auto meta=readText(mod/marker);
    check(meta.find("WarhammerBoltgunMount")!=std::string::npos,
          "Cannot identify this loader. No files were replaced.");
    const auto mods=readText(mod/"Mods/mods.txt");
    check(mods==list || mods==std::string(list)+"\n","Custom mod list detected.");
    for (auto& e:fs::directory_iterator(mod/"Mods")) {
        if (!e.is_directory()) continue;
        regular(e.path(),true);
        check(e.path().filename()=="shared" || e.path().filename()=="BoltgunHorde",
              "Other UE4SS mods are installed. Leave them in place and use a separate installation.");
    }
    Hashes h;
    for (const auto& key:names) {
        auto file=(key=="dwmapi.dll" ? bin : mod)/key;
        regular(file);
        auto hash=bg::sha256(file);
        check(meta.find(hash)!=std::string::npos,"The installed "+key+" has changed. Nothing replaced.");
        h.emplace(key,hash);
    }
    verifyDlls(h);
    return h;
}
struct Bundle {
    std::map<std::string,fs::path> files;
    Hashes hashes;
    Bundle(const fs::path& release,const fs::path& data) {
        for (auto& name:names) {
            const std::string prefix="Mods/BoltgunHorde/";
            auto file=name.starts_with(prefix) ? data/name.substr(prefix.size()) :
                (name=="dwmapi.dll" ? release : release/"ue4ss")/name;
            regular(file);
            files[name]=file;
            hashes[name]=bg::sha256(file);
        }
        verifyDlls(hashes);
        std::istringstream config(readText(data/"source.ini"));
        std::string pak;
        check(std::getline(config,pak) && config.peek()==std::char_traits<char>::eof(),
              "This bundle uses an outdated source.ini. Rebuild it with the current level reader.");
        const auto archive=bg::configPath(pak);
        check(archive.is_absolute() && fs::is_regular_file(archive),
              "The Boltgun archive listed in source.ini is missing.");
        auto script=readText(data/"Scripts/main.lua");
        check(script.find("-boltgunhorde")!=std::string::npos &&
              script.find("USE PLAY HORDE.CMD")==std::string::npos,"This mod predates the Steam menu. Rebuild it first.");
        auto ini=readText(release/"ue4ss/UE4SS-settings.ini");
        for (const auto* key:{"ModsFolderPath","ControllingModsTxt"}) {
            std::istringstream lines(ini);
            for (std::string line;std::getline(lines,line);) {
                std::erase_if(line,[](char c){return c==' ' || c=='\t' || c=='\r';});
                if (line.starts_with(std::string(key)+"="))
                    check(line==std::string(key)+"=","UE4SS mod path overrides are unsupported.");
            }
        }
    }
    void stage(const fs::path& temp) const {
        for (auto& [key,source]:files) {
            const auto dest=(key=="dwmapi.dll" ? temp : temp/"ue4ss")/key;
            fs::create_directories(dest.parent_path());
            fs::copy_file(source,dest);
            check(bg::sha256(dest)==hashes.at(key),"Staged file verification failed for "+key);
        }
        writeText(temp/"ue4ss/Mods/mods.txt",std::string(list)+"\n");
        writeText(temp/"ue4ss"/marker,manifest(hashes));
    }
};
// Windows can hold a newly written reader open briefly. Retry only a move
// that failed for access/sharing reasons. Never overwrite a conflicting path.
void moveComponent(const fs::path& source,const fs::path& dest) {
    for (int attempt=0; ; ++attempt) {
        if (MoveFileW(source.c_str(),dest.c_str())) return;
        const auto error=GetLastError();
        if (attempt==20 || (error!=ERROR_ACCESS_DENIED && error!=ERROR_SHARING_VIOLATION))
            throw fs::filesystem_error("Could not move mod files",source,dest,
                                       std::error_code(static_cast<int>(error),std::system_category()));
        Sleep(100);
    }
}
// Both siblings move within the same volume. Only enable the loader
// when the reader, generated Lua and original-game paths are in place.
void moveInstall(const fs::path& from,const fs::path& to,bool enable) {
    const auto first=enable?"ue4ss":"dwmapi.dll";
    const auto last=enable?"dwmapi.dll":"ue4ss";
    moveComponent(from/first,to/first);
    try { moveComponent(from/last,to/last); }
    catch (...) { moveComponent(to/first,from/first); throw; }
}
fs::path selfFolder() {
    wchar_t path[32768]{};
    const auto length=GetModuleFileNameW(nullptr,path,32768);
    check(length && length<32768,"Cannot locate the patcher.");
    return fs::path(path).parent_path();
}

const fs::path pakFile="Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak";
fs::path gameBin(const fs::path& root) {
    check(root.is_absolute() && fs::is_regular_file(root/"Boltgun2.exe"),
          "Choose the Boltgun 2 folder that contains Boltgun2.exe.");
    auto bin=root;
    regular(root,true);
    for (const auto* name:{"Boltgun2","Binaries","Win64"}) {
        bin/=name;
        regular(bin,true);
    }
    const auto exe=bin/"Boltgun2-Win64-Shipping.exe";
    regular(exe);
    check(bg::sha256(exe)==shipping,"This version of Boltgun 2 is unsupported. No files changed.");
    return bin;
}

void validateInputs(const bg::InstallPaths& paths) {
    if (!paths.bundle.empty()) {
        check(fs::is_regular_file(paths.bundle/"generated/BoltgunHorde/source.ini"),
              "The selected bundle has no generated Horde files.");
        return;
    }
    check(paths.source.is_absolute() && fs::is_regular_file(paths.source/pakFile),
          "Choose the first Boltgun folder. The game archive is missing.");
    const auto data=paths.target/"Boltgun2/Content/Paks";
    for (const auto* file:{"global.ucas","Boltgun2-Windows.utoc","Boltgun2-Windows.ucas"})
        check(fs::is_regular_file(data/file),"Boltgun 2 is missing "+std::string(file)+". Verify its files in Steam.");
    if (!FindResourceW(nullptr,MAKEINTRESOURCEW(304),MAKEINTRESOURCEW(10)))
        check(fs::is_regular_file(selfFolder()/"ue4ss-release/dwmapi.dll"),
              "This build needs the ue4ss-release folder next to the patcher.");
}

// Resources 301-308 are supplied by patch_resources.cmake. The game archives
// stay in their Steam libraries and the reader generates the tables locally.
struct LocalBuild {
    fs::path temp,release,data;
    ~LocalBuild() {
        if (!temp.empty()) {
            std::error_code ec;
            fs::remove_all(temp,ec); // Only this invocation's newly created build directory.
        }
    }
    void unpack(WORD id,const fs::path& file) {
        auto info=FindResourceW(nullptr,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        check(info!=nullptr,"An embedded file is missing. Rebuild the patcher.");
        auto size=SizeofResource(nullptr,info);
        auto bytes=LockResource(LoadResource(nullptr,info));
        check(size && bytes,"Cannot open an embedded file.");
        fs::create_directories(file.parent_path());
        std::ofstream out(file,std::ios::binary);
        out.write(static_cast<const char*>(bytes),size);
        out.close();
        check(bool(out),"Cannot unpack the patcher. Check free space in the temporary folder.");
    }
    void prepare(const bg::InstallPaths& paths) {
        if (!paths.bundle.empty()) {
            release=paths.bundle/"ue4ss-release";
            data=paths.bundle/"generated/BoltgunHorde";
            return;
        }
        auto base=fs::temp_directory_path();
        temp=scratch(base,L"BoltgunHorde-build-");
        const auto reader=temp/"BoltgunMount.exe";
        unpack(301,reader);
        unpack(302,temp/"HordeReader.dll");
        unpack(303,temp/"main.lua");
        if (FindResourceW(nullptr,MAKEINTRESOURCEW(304),MAKEINTRESOURCEW(10))) {
            release=temp/"ue4ss-release";
            unpack(304,release/"dwmapi.dll");
            unpack(305,release/"ue4ss/UE4SS.dll");
            unpack(306,release/"ue4ss/UE4SS-settings.ini");
            unpack(307,release/"ue4ss/LICENSE");
            unpack(308,release/"ue4ss/Mods/shared/UEHelpers/UEHelpers.lua");
        } else release=selfFolder()/"ue4ss-release";

        // No shell. Escape any trailing backslashes before closing each argument.
        auto quote=[](const fs::path& path) {
            const auto& s=path.native();
            check(!s.empty() && s.find(L'"')==s.npos,"Remove quotation marks from the paths.");
            auto last=s.find_last_not_of(L'\\');
            return L"\""+s+std::wstring(s.size()-(last+1),L'\\')+L"\"";
        };
        auto cmd=quote(reader)+L" --source "+quote(paths.source)+L" --target "+quote(paths.target)+
                 L" --runtime "+quote(temp/"main.lua")+L" --output "+quote(temp/"generated");
        STARTUPINFOW si{};
        si.cb=sizeof(si);
        PROCESS_INFORMATION pi{};
        check(CreateProcessW(reader.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                             nullptr,temp.c_str(),&si,&pi)!=0,"Could not start the level reader.");
        CloseHandle(pi.hThread);
        DWORD exitCode=1;
        if (WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(pi.hProcess,&exitCode);
        CloseHandle(pi.hProcess);
        check(!exitCode,"Couldn't read the arena. Verify both games in Steam.");
        data=temp/"generated/BoltgunHorde";
    }
};

std::wstring wide(const std::string& message) {
    auto len=MultiByteToWideChar(CP_UTF8,0,message.c_str(),-1,nullptr,0);
    std::wstring text(len,L'\0');
    if (len>0) {
        MultiByteToWideChar(CP_UTF8,0,message.c_str(),-1,text.data(),len);
        text.pop_back();
    }
    return text;
}
} // namespace

void bg::discover(InstallPaths& paths) {
    const bool needSource=paths.source.empty() && paths.bundle.empty();
    if (!paths.target.empty() && !needSource) return;
    auto games=findSteamGames();
    if (paths.target.empty() && games.targets.size()==1) paths.target=games.targets.front();
    if (needSource && games.sources.size()==1) paths.source=games.sources.front();
}

bg::Report bg::inspect(const InstallPaths& paths) {
    Report report;
    try {
        const auto bin=gameBin(paths.target);
        const auto patched=launcher(paths.target,"status")=="patched";
        const auto loaded=!installed(bin).empty();
        report.patched=patched && loaded;
        report.canRestore=patched || loaded;
        report.heading=report.patched?L"Installed":report.canRestore?L"Incomplete":L"Not installed";
        report.detail=report.patched ? L"Start Boltgun 2 in Steam and select Horde Mode from the main menu." :
            report.canRestore ? L"Update the mod to finish the installation, or restore the original launcher." :
            L"Installation backs up Boltgun2.exe and adds Horde Mode to the main menu.";
        if (loaded) {
            // An older installation has a second path. Never resolve it, even
            // when deciding whether the old reader can be replaced.
            std::ifstream config(bin/"ue4ss/Mods/BoltgunHorde/source.ini");
            std::string pak;
            std::error_code ec;
            if (!std::getline(config,pak) || config.peek()!=std::char_traits<char>::eof()) {
                report.needsUpdate=true;
                report.heading=L"Update needed";
                report.detail=L"Select Update mod to install the new level reader.";
            } else if (!paths.source.empty() && !fs::equivalent(configPath(pak),paths.source/pakFile,ec)) {
                report.needsUpdate=true;
                report.detail=L"Select Update mod to use the new Boltgun folder.";
            }
        }
        validateInputs(paths);
        report.canApply=true;
    } catch (const std::exception& e) {
        if (report.heading.empty()) report.heading=L"Check files";
        report.detail=wide(e.what());
        report.error=true;
    }
    return report;
}

void bg::change(const InstallPaths& paths,bool apply) {
    closed();
    const auto& root=paths.target;
    const auto bin=gameBin(root);
    bg::launcher(root,"status");
    const auto old=installed(bin);
    if (!apply) {
        if (old.empty()) { bg::launcher(root,"restore"); return; }
        auto backup=scratch(bin,L"BoltgunHorde-disabled-");
        closed();
        moveInstall(bin,backup,false);
        try { bg::launcher(root,"restore"); }
        catch (...) { moveInstall(backup,bin,true); throw; }
        return;
    }
    validateInputs(paths);
    LocalBuild build;
    build.prepare(paths);
    const Bundle bundle(build.release,build.data);
    if (old==bundle.hashes) { closed(); bg::launcher(root,"apply"); return; }
    const auto temp=scratch(bin,L"BoltgunHorde-stage-");
    bundle.stage(temp);
    const auto backup=old.empty()?fs::path{}:scratch(bin,L"BoltgunHorde-disabled-");
    closed();
    if (!old.empty()) moveInstall(bin,backup,false);
    bool placed=false;
    try {
        moveInstall(temp,bin,true);
        placed=true;
        check(installed(bin)==bundle.hashes,"Installed mod verification failed.");
        bg::launcher(root,"apply");
    } catch (...) {
        if (placed) moveInstall(bin,temp,false);
        if (!old.empty()) moveInstall(backup,bin,true);
        throw;
    }
    std::error_code ignored;
    fs::remove(temp,ignored); // Empty staging directory only.
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    try {
        int argc=0;
        auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        check(argv!=nullptr,"Cannot read arguments.");
        std::vector<std::wstring> args(argv+1,argv+argc);
        LocalFree(argv);
        bg::InstallPaths paths;
        std::wstring action;
        for (size_t i=0;i<args.size();++i) {
            auto key=args[i];
            if (key==L"--target" || key==L"--source" || key==L"--bundle") {
                check(++i<args.size() && !args[i].empty() && !args[i].starts_with(L"--"),"A path is missing.");
                auto& dest=key==L"--target"?paths.target:key==L"--source"?paths.source:paths.bundle;
                check(dest.empty(),"A path was supplied twice.");
                dest=fs::absolute(args[i]);
            } else {
                check(action.empty() && (key==L"--apply" || key==L"--restore" || key==L"--status"
                      || key==L"--check" || key==L"--gui"),"Use --apply, --restore, --check, --status or --gui.");
                action=key;
            }
        }
        if (args.empty() || action==L"--gui") {
            check(paths.bundle.empty(),"Use --bundle only with --apply.");
            return bg::patchWindow(paths);
        }
        check(!action.empty(),"Choose --apply, --restore, --check, --status or --gui.");
        if (!paths.bundle.empty())
            check(action==L"--apply" && paths.source.empty(),
                  "A prebuilt bundle already specifies the Boltgun archive.");
        if (action==L"--apply" || action==L"--check") bg::discover(paths);
        else if (paths.target.empty()) {
            auto games=bg::findSteamGames();
            if (games.targets.size()==1) paths.target=games.targets.front();
        }
        check(!paths.target.empty(),"Specify the Boltgun 2 folder with --target.");
        if (action==L"--status") return bg::launcher(paths.target,"status")=="patched"?0:2;
        if (action==L"--check") {
            auto report=bg::inspect(paths);
            check(!report.error,bg::utf8Path(report.detail));
            return 0;
        }
        bg::change(paths,action==L"--apply");
        return 0;
    } catch (const std::exception& e) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        DWORD written=0;
        auto message=std::string("Boltgun Horde patcher: ")+e.what()+"\r\n";
        WriteFile(GetStdHandle(STD_ERROR_HANDLE),message.data(),static_cast<DWORD>(message.size()),&written,nullptr);
        return 1;
    }
}
