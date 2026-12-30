// Lua's io.popen goes through cmd.exe on Windows. Start only the sibling
// reader and inherit just its pipe and NUL. No console or shell is created.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace {
struct Handle {
    HANDLE value;
    ~Handle() { if (value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
};
struct Attributes {
    LPPROC_THREAD_ATTRIBUTE_LIST list;
    ~Attributes() { DeleteProcThreadAttributeList(list); }
};

bool start(const wchar_t* mode,bool duplex=false) {
    wchar_t path[32768];
    const auto size=GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase),path,32768);
    if (!size || size>=32768) return false;
    std::wstring exe(path,size);
    exe.resize(exe.find_last_of(L'\\')+1);
    exe+=L"BoltgunMount.exe";
    auto args=L"\""+exe+L"\" --pipe-"+mode+L" "+
              std::to_wstring(GetCurrentProcessId());

    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    const auto name=std::wstring(LR"(\\.\pipe\BoltgunHorde-)")+mode;
    const DWORD access=duplex ? PIPE_ACCESS_DUPLEX : PIPE_ACCESS_OUTBOUND;
    Handle pipe{CreateNamedPipeW(name.c_str(),access|FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE|PIPE_NOWAIT|PIPE_REJECT_REMOTE_CLIENTS,1,262144,4096,5000,&sa)};
    if (pipe.value==INVALID_HANDLE_VALUE) return false;
    Handle null{CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        &sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if (null.value==INVALID_HANDLE_VALUE) return false;

    SIZE_T bytes=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    if (!bytes) return false;
    std::vector<unsigned char> memory(bytes);
    auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
    if (!InitializeProcThreadAttributeList(list,1,0,&bytes)) return false;
    Attributes cleanup{list};
    HANDLE allowed[]{pipe.value,null.value};
    if (!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                  allowed,sizeof(allowed),nullptr,nullptr)) return false;
    STARTUPINFOEXW info{};
    info.lpAttributeList=list;
    info.StartupInfo.cb=sizeof(info);
    info.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    info.StartupInfo.hStdOutput=pipe.value;
    info.StartupInfo.hStdError=info.StartupInfo.hStdInput=null.value;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,
                        CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,
                        nullptr,nullptr,&info.StartupInfo,&process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
}

// Called by package.loadlib with true on the Lua stack. Return that argument
// on success and zero values on failure, without linking to another Lua VM.
struct lua_State;
extern "C" __declspec(dllexport) int open_scene(lua_State*) noexcept {
    try { return start(L"scene") ? 1 : 0; } catch (...) { return 0; }
}
extern "C" __declspec(dllexport) int open_card(lua_State*) noexcept {
    try { return start(L"card") ? 1 : 0; } catch (...) { return 0; }
}
extern "C" __declspec(dllexport) int open_effects(lua_State*) noexcept {
    try { return start(L"effects",true) ? 1 : 0; } catch (...) { return 0; }
}
