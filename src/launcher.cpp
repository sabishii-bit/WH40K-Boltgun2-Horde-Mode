#include "launcher.hpp"

#include <array>
#include <stdexcept>
#include <system_error>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

namespace bg {
namespace {
namespace fs=std::filesystem;
// Pin the complete, unsigned UE BootstrapPackagedGame files, including every
// unrelated resource. Never patch a different Steam build or undo another mod.
constexpr char original[]="FC650A99C17523A369A6CA8BCC19AA189319D7FFA0EA8819D8FDE8BB9CB2EDA1";
constexpr char patched[] ="7A03A3116151CCF23393737650AB93AA182481FBFABCDF539409ED78162F4D8A";
constexpr DWORD length=253440;

[[noreturn]] void fail(const char* message,DWORD error=GetLastError()) {
    throw std::system_error(static_cast<int>(error),std::system_category(),message);
}

std::string digest_file(HANDLE file) {
    struct Hash {
        BCRYPT_ALG_HANDLE provider{};
        BCRYPT_HASH_HANDLE handle{};
        ~Hash() {
            if (handle) BCryptDestroyHash(handle);
            if (provider) BCryptCloseAlgorithmProvider(provider,0);
        }
    } hash;
    if (BCryptOpenAlgorithmProvider(&hash.provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0 ||
        BCryptCreateHash(hash.provider,&hash.handle,nullptr,0,nullptr,0,0)<0)
        throw std::runtime_error("Cannot initialize SHA-256");
    std::array<UCHAR,65536> chunk;
    DWORD count=0;
    for (;;) {
        if (!ReadFile(file,chunk.data(),static_cast<DWORD>(chunk.size()),&count,nullptr))
            fail("Cannot read file for SHA-256");
        if (!count) break;
        if (BCryptHashData(hash.handle,chunk.data(),count,0)<0)
            throw std::runtime_error("Cannot update SHA-256");
    }
    std::array<UCHAR,32> digest{};
    if (BCryptFinishHash(hash.handle,digest.data(),static_cast<ULONG>(digest.size()),0)<0)
        throw std::runtime_error("Cannot finalize SHA-256");
    constexpr char hex[]="0123456789ABCDEF";
    std::string result;
    for (auto b:digest) {
        result+=hex[b>>4];
        result+=hex[b&15];
    }
    return result;
}

std::string fingerprint(const fs::path& path,bool optional=false,bool bootstrap=true) {
    // Refuse links and bound file reads even for an unexpected installation.
    struct File {
        HANDLE handle;
        ~File() { if (handle!=INVALID_HANDLE_VALUE) CloseHandle(handle); }
    } file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)};
    if (file.handle==INVALID_HANDLE_VALUE) {
        const auto error=GetLastError();
        if (optional && error==ERROR_FILE_NOT_FOUND) return {};
        fail("Cannot open file for SHA-256",error);
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.handle,&info)) fail("Cannot inspect file for SHA-256");
    if (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))
        throw std::runtime_error("Expected a regular file for SHA-256");
    if (bootstrap && (info.nNumberOfLinks!=1 || info.nFileSizeHigh || info.nFileSizeLow!=length))
        throw std::runtime_error("Unexpected launcher file or backup. Check the game version and file type.");
    return digest_file(file.handle);
}

void update_arguments(const fs::path& stage) {
    // Only RT_RCDATA 202 (bootstrap command line). 201 names the actual game.
    wchar_t arguments[]=L"Boltgun2 -BoltgunHorde";
    const auto update=BeginUpdateResourceW(stage.c_str(),FALSE);
    if (!update) fail("Cannot open staged bootstrap resources");
    if (!UpdateResourceW(update,MAKEINTRESOURCEW(10),MAKEINTRESOURCEW(202),0x0409,
                         arguments,sizeof(arguments))) {
        const auto error=GetLastError();
        EndUpdateResourceW(update,TRUE);
        fail("Cannot set the Horde bootstrap argument",error);
    }
    if (!EndUpdateResourceW(update,FALSE)) fail("Cannot finish staged bootstrap resources");
}

struct Staged {
    fs::path path;
    Staged(const fs::path& source,const fs::path& target)
        : path(target/(L"Boltgun2.exe.BoltgunHorde."+std::to_wstring(GetCurrentProcessId())+L".tmp")) {
        if (!CopyFileW(source.c_str(),path.c_str(),TRUE)) fail("Cannot stage launcher");
    }
    ~Staged() { if (!path.empty()) DeleteFileW(path.c_str()); }
    Staged(const Staged&)=delete;
    Staged& operator=(const Staged&)=delete;
};
} // namespace

std::string sha256(const std::filesystem::path& file) {
    return fingerprint(file,false,false);
}

std::string launcher(const std::filesystem::path& target,std::string_view action) {
    if (action!="apply" && action!="restore" && action!="status")
        throw std::invalid_argument("Expected launcher action apply, restore or status");
    const auto root=fs::absolute(target);
    const auto exe=root/L"Boltgun2.exe";
    const auto backup=root/L"Boltgun2.exe.BoltgunHorde.bak";
    const auto before=fingerprint(exe);
    if (before!=original && before!=patched)
        throw std::runtime_error("Unknown Boltgun2.exe SHA-256. Refusing to replace an updated or modified launcher.");
    const auto saved=fingerprint(backup,true);
    if ((!saved.empty() || before==patched) && saved!=original)
        throw std::runtime_error("Missing or modified Boltgun2.exe.BoltgunHorde.bak. Cannot verify the original.");
    if (action=="status" || (action=="apply" && before==patched) || (action=="restore" && before==original))
        return before==original?"original":"patched";

    const bool apply=action=="apply";
    Staged stage(apply?exe:backup,root);
    if (fingerprint(stage.path)!=original) throw std::runtime_error("Staged launcher is not the original");
    if (apply) update_arguments(stage.path);
    const auto expected=apply?patched:original;
    if (fingerprint(stage.path)!=expected) throw std::runtime_error("Unexpected staged launcher SHA-256");
    if (apply && saved.empty() && !CopyFileW(exe.c_str(),backup.c_str(),TRUE))
        fail("Cannot create launcher backup");
    // Re-check both files immediately before a same-directory replacement.
    if (fingerprint(backup)!=original || fingerprint(exe)!=before)
        throw std::runtime_error("Launcher or backup changed while staging");
    if (!ReplaceFileW(exe.c_str(),stage.path.c_str(),nullptr,0,nullptr,nullptr))
        fail("Cannot replace launcher. Close Boltgun 2 and retry");
    stage.path.clear();
    if (fingerprint(exe)!=expected) throw std::runtime_error("Launcher changed after replacement");
    if (!apply && fingerprint(backup)==original && !DeleteFileW(backup.c_str()))
        fail("Launcher restored but could not remove backup");
    return apply?"patched":"original";
}
} // namespace bg
