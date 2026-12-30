#include "steam_paths.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs=std::filesystem;

static void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

static void write(const fs::path& file,const std::string& content="fixture") {
    fs::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    out<<content;
    out.close();
    require(bool(out),"Could not write fixture.");
}

static std::string vdfPath(const fs::path& file) {
    const auto utf8=file.u8string();
    std::ostringstream out;
    out<<std::quoted(std::string(utf8.begin(),utf8.end()));
    return out.str();
}

static void test(const fs::path& root) {
    const auto client=root/"client";
    const auto modern=root/L"Games \u03b1";
    const auto legacy=root/"Secondary library";
    const auto source=modern/L"steamapps/common/Boltgun \u03b1";
    const auto target=legacy/"steamapps/common/Custom sequel";
    const auto pak="Boltgun/Content/Paks/Boltgun-WindowsNoEditor.pak";
    const auto shipping="Boltgun2/Binaries/Win64/Boltgun2-Win64-Shipping.exe";
    write(client/"steamapps/libraryfolders.vdf",
          "\xef\xbb\xbf\"libraryfolders\" { // Steam library\n \"0\" {\"path\" "+vdfPath(modern)+
          " \"apps\" { \"2005010\" \"123\" }} \"1\" { \"path\" "+vdfPath(modern)+" }}");
    write(client/"config/libraryfolders.vdf","\"LibraryFolders\" {\"1\" "+vdfPath(legacy)+"}");
    write(modern/"steamapps/appmanifest_2005010.acf",
          R"("AppState" { "appid" "2005010" "installdir" "Boltgun α" "Other" { "installdir" "Wrong" } })");
    write(legacy/"steamapps/appmanifest_3115160.acf",
          R"("AppState" { "appid" "3115160" "installdir" "Custom sequel" })");
    write(source/pak);
    write(target/"Boltgun2.exe");
    require(bg::scanSteamLibraries({client}).targets.empty(),"Accepted partial install.");
    write(target/shipping);
    auto games=bg::scanSteamLibraries({client,client/".",root/"Missing"});
    require(games.sources.size()==1 && games.sources[0]==source,"Modern library or UTF-8 name missed.");
    require(games.targets.size()==1 && games.targets[0]==target,"Legacy library missed.");

    const auto local=client/"steamapps/common/Boltgun";
    write(local/pak);
    const auto localTarget=client/"steamapps/common/Boltgun2";
    write(localTarget/"Boltgun2.exe");
    write(localTarget/shipping);
    write(client/"steamapps/libraryfolders.vdf","\"libraryfolders\" { \"0\" { \"path\" \"truncated");
    write(client/"steamapps/appmanifest_2005010.acf",
          R"("AppState" { "appid" "2005010" "installdir" "../outside" })");
    write(client/"steamapps/outside"/pak);
    games=bg::scanSteamLibraries({client});
    require(games.sources.size()==1 && games.sources[0]==local,"Unsafe manifest or malformed VDF.");
    require(games.targets.size()==2 && games.targets[0]==localTarget &&
            games.targets[1]==target,"Distinct installs were lost.");
    games=bg::scanSteamLibraries({});
    require(games.sources.empty() && games.targets.empty(),"Empty search used an implicit game path.");
}

int main() try {
    const auto root=fs::temp_directory_path()/("boltgun-steam-"+std::to_string(GetCurrentProcessId())+
                                              "-"+std::to_string(GetTickCount64()));
    require(fs::create_directory(root),"Cannot create temporary library.");
    try { test(root); }
    catch (...) { fs::remove_all(root); throw; }
    fs::remove_all(root);
    std::cout<<"Passed Steam library discovery.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
