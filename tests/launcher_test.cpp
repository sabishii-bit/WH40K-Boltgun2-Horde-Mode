#include "launcher.hpp"

#include <cstring>
#include <cwchar>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace fs=std::filesystem;

static void require(bool ok,const char* what) {
    if (!ok) throw std::runtime_error(what);
}

static std::string content(const fs::path& file) {
    std::ifstream in(file,std::ios::binary);
    require(bool(in),"Cannot open fixture");
    return {std::istreambuf_iterator<char>(in),{}};
}

static void write(const fs::path& file,const std::string& bytes) {
    std::ofstream out(file,std::ios::binary);
    out<<bytes;
    out.close();
    require(bool(out),"Cannot write fixture");
}

static void resource(const fs::path& exe,const wchar_t* arguments) {
    // Map resources as data only. Never launch the game from the test.
    const auto module=LoadLibraryExW(exe.c_str(),nullptr,
                                    LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE|LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    require(module!=nullptr,"Cannot read fixture resources");
    auto matches=[&](WORD id,const wchar_t* value) {
        const auto item=FindResourceExW(module,MAKEINTRESOURCEW(10),MAKEINTRESOURCEW(id),0x0409);
        if (!item || SizeofResource(module,item)!=(wcslen(value)+1)*sizeof(wchar_t)) return false;
        const auto data=LockResource(LoadResource(module,item));
        return data && std::memcmp(data,value,SizeofResource(module,item))==0;
    };
    const bool ok=matches(201,LR"(Boltgun2\Binaries\Win64\Boltgun2-Win64-Shipping.exe)") &&
                  matches(202,arguments);
    FreeLibrary(module);
    require(ok,"Unexpected bootstrap arguments or target");
}

static void test(const fs::path& source,const fs::path& root) {
    const auto exe=root/"Boltgun2.exe";
    const auto backup=root/"Boltgun2.exe.BoltgunHorde.bak";
    fs::copy_file(source,exe);
    const auto clean=content(exe);
    require(bg::sha256(exe)=="FC650A99C17523A369A6CA8BCC19AA189319D7FFA0EA8819D8FDE8BB9CB2EDA1",
            "Wrong streaming SHA-256");
    auto run=[&](std::string_view action) { return bg::launcher(root,action); };
    auto reject=[&](std::string_view action) {
        try { run(action); }
        catch (const std::exception&) { return; }
        throw std::runtime_error("Unexpected launcher operation accepted");
    };
    require(run("status")=="original" && !fs::exists(backup),"Status modified the original");
    resource(exe,L"Boltgun2");
    require(run("apply")=="patched","Apply failed");
    const auto patched=content(exe);
    resource(exe,L"Boltgun2 -BoltgunHorde");
    require(clean!=patched && content(backup)==clean,"Bad backup");
    require(run("status")=="patched" && run("apply")=="patched" &&
            content(exe)==patched && content(backup)==clean,"Apply is not idempotent");

    // A change outside the command-line resource must block both directions.
    auto foreign=patched;
    foreign.back()^=1;
    write(exe,foreign);
    reject("status");
    reject("apply");
    reject("restore");
    require(content(exe)==foreign && content(backup)==clean,"Clobbered launcher update");
    write(exe,patched);
    fs::remove(backup);
    reject("restore");
    reject("apply");
    require(content(exe)==patched && !fs::exists(backup),"Recreated a missing original");
    write(backup,foreign);
    reject("restore");
    require(content(exe)==patched && content(backup)==foreign,"Clobbered modified backup");
    write(backup,clean);
    require(run("restore")=="original" && run("restore")=="original","Restore is not idempotent");
    require(content(exe)==clean && !fs::exists(backup),"Restore did not recover the exact original");
    resource(exe,L"Boltgun2");

    write(backup,foreign);
    reject("apply");
    require(content(exe)==clean && content(backup)==foreign,"Overwrote an unrelated backup");
    write(backup,clean);
    require(run("apply")=="patched" && run("restore")=="original","Failed after Steam restored original");
    require(content(exe)==clean && content(source)==clean,"Source or restored launcher changed");
}

int main(int argc,char** argv) try {
    if (argc!=2) return 2;
    fs::path source=fs::absolute(argv[1]);
    if (fs::is_directory(source)) source/="Boltgun2.exe";
    // The installed game may already be patched. Use its verified, untouched
    // original for the fixture and leave both installed files in place.
    if (source.filename()=="Boltgun2.exe" && bg::launcher(source.parent_path(),"status")=="patched")
        source+=L".BoltgunHorde.bak";
    const auto root=fs::current_path()/("launcher-test-"+std::to_string(GetCurrentProcessId()));
    require(fs::create_directory(root),"Cannot create private launcher test folder");
    try {
        test(source,root);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(root,ignored);
        throw;
    }
    fs::remove_all(root);
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
