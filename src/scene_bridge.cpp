// Bulk import for the UE4SS build pinned by the patcher (5ae7451e, MSVC x64).
// Use the loader's Lua wrapper and reflected functions on the game thread.
// Resolve them lazily so the pipe helper also works without UE4SS installed.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "scene_batch.hpp"
#include "launcher.hpp"
#include <bit>

struct lua_State;
namespace {
using namespace bg::scene;
using Object=void*;
using Field=void*;

HMODULE supportedLoader() {
    static auto dll=[]() -> HMODULE {
        auto mod=GetModuleHandleW(L"UE4SS.dll");
        wchar_t path[32768];
        auto n=mod ? GetModuleFileNameW(mod,path,32768) : 0;
        return n && n<32768 && bg::sha256(path)==bg::loaderHash ? mod : nullptr;
    }();
    return dll;
}

template<class Fn> Fn* symbol(const char* name) {
    auto dll=supportedLoader();
    auto fn=dll ? GetProcAddress(dll,name) : nullptr;
    if (!fn) throw std::runtime_error("Missing UE4SS export");
    return std::bit_cast<Fn*>(fn);
}

// LuaMadeSimple::Lua is a non-owning wrapper of the calling VM. The constructor
// and destructor, stack operations and UObject wrapping all belong to UE4SS.
struct Lua {
    // 168 bytes on the pinned x64 build, including the optional metatable
    // callbacks and registry. The patcher requires the exact loader hash.
    alignas(8) std::byte storage[256]{};
    using Destroy=void(void*);
    static void destroy(void* wrapper) {
        static auto dispose=symbol<Destroy>("??1Lua@LuaMadeSimple@RC@@QEAA@XZ");
        dispose(wrapper);
    }
    explicit Lua(lua_State* state,int count) {
        static auto init=symbol<void*(void*,lua_State*)>("??0Lua@LuaMadeSimple@RC@@QEAA@PEAUlua_State@@@Z");
        static auto top=symbol<int(void*)>("?get_stack_size@Lua@LuaMadeSimple@RC@@QEBAHXZ");
        if (!state) throw std::runtime_error("Missing Lua VM");
        init(storage,state);
        if (top(storage)!=count) {
            destroy(storage);
            throw std::runtime_error("Unexpected argument count");
        }
    }
    ~Lua() { destroy(storage); }
    std::string_view string() {
        static auto check=symbol<bool(void*,int)>("?is_string@Lua@LuaMadeSimple@RC@@QEBA_NH@Z");
        // MSVC passes storage for this 16-byte return value after 'this'.
        static auto pop=symbol<std::string_view*(void*,std::string_view*,int)>(
            "?get_string@Lua@LuaMadeSimple@RC@@QEBA?AV?$basic_string_view@DU?$char_traits@D@std@@@std@@H@Z");
        if (!check(storage,1)) throw std::runtime_error("Expected a string");
        std::string_view view;
        pop(storage,&view,1);
        return view;
    }
    int64_t number() {
        static auto check=symbol<bool(void*,int)>("?is_integer@Lua@LuaMadeSimple@RC@@QEBA_NH@Z");
        static auto pop=symbol<int64_t(void*,int)>("?get_integer@Lua@LuaMadeSimple@RC@@QEBA_JH@Z");
        if (!check(storage,1)) throw std::runtime_error("Expected an integer");
        return pop(storage,1);
    }
    int result(int64_t n) {
        static auto push=symbol<void(void*,int64_t)>("?set_integer@Lua@LuaMadeSimple@RC@@QEBAX_J@Z");
        push(storage,n);
        return 1;
    }
};

Object find(const wchar_t* path) {
    static auto ready=symbol<bool()>("?IsAvailable@FUObjectHashTables@Unreal@RC@@SA_NXZ");
    static auto lookup=symbol<Object(Object,const wchar_t*,bool,bool)>(
        "?StaticFindObjectByPath@FUObjectHashTables@Unreal@RC@@SAPEAVUObject@23@PEAVUClass@23@PEB_W_N2@Z");
    return ready() ? lookup(nullptr,path,false,false) : nullptr;
}

// The Lua caller holds a live UE4SS reference for this synchronous call.
// Do not look up transient actors by their full paths or retain their addresses.
Object instance(Lua& lua,Object type) {
    static auto isA=symbol<bool(Object,Object)>("?IsA@UObjectBase@Unreal@RC@@QEBA_NPEAVUClass@23@@Z");
    auto obj=reinterpret_cast<Object>(lua.number());
    return obj && type && isA(obj,type) ? obj : nullptr;
}

struct Array {
    void* data;
    int32_t count,capacity;
    template<class T> static Array borrow(std::vector<T>& v) {
        auto n=static_cast<int32_t>(v.size());
        return {v.data(),n,n};
    }
};
struct Import { Object context; Array png; Object result; };
struct Section {
    int32_t index;
    Array vertices,indices,normals,uv,colors,tangents;
    bool collision;
};
static_assert(sizeof(Import)==32 && offsetof(Section,collision)==104);

struct Parameter { int offset,size,stride=0; };
using Dispatch=void(Object,Object,void*);
struct Function {
    Dispatch* call=symbol<Dispatch>("?ProcessEvent@UObject@Unreal@RC@@QEAAXPEAVUFunction@23@PEAX@Z");
    Object fn;
    Function(const wchar_t* path,std::initializer_list<Parameter> layout,size_t size):fn(find(path)) {
        const auto count=symbol<const uint8_t&(Object)>("?GetNumParms@UFunction@Unreal@RC@@QEBAAEBEXZ");
        const auto bytes=symbol<const uint16_t&(Object)>("?GetParmsSize@UFunction@Unreal@RC@@QEBAAEBGXZ");
        const auto first=symbol<Field(Object)>("?GetFirstProperty@UStruct@Unreal@RC@@QEAAPEAVFProperty@23@XZ");
        const auto next=symbol<Field&(Field)>("?GetNext@FField@Unreal@RC@@AEAAAEAPEAV123@XZ");
        const auto offset=symbol<const int&(Field)>("?GetOffset_Internal@FProperty@Unreal@RC@@QEBAAEBHXZ");
        const auto width=symbol<const int&(Field)>("?GetElementSize@FProperty@Unreal@RC@@QEBAAEBHXZ");
        const auto inner=symbol<Field&(Field)>("?GetInner@FArrayProperty@Unreal@RC@@QEAAAEAPEAVFProperty@23@XZ");
        if (!fn || count(fn)!=layout.size() || bytes(fn)>size || bytes(fn)<=layout.end()[-1].offset)
            throw std::runtime_error("Unexpected function signature");
        Field p=first(fn);
        for (auto [at,element,stride]:layout) {
            if (!p || offset(p)!=at || width(p)!=element ||
                (stride && (!inner(p) || width(inner(p))!=stride)))
                throw std::runtime_error("Unexpected parameter layout");
            p=next(p);
        }
    }
};
}

// All arrays are read-only inputs to synchronous engine functions. The engine
// owns the copied section and texture. No reference to these buffers survives.
extern "C" __declspec(dllexport) int import_map(lua_State* state) noexcept {
    try {
        static const Function import(L"/Script/Engine.KismetRenderingLibrary:ImportBufferAsTexture2D",
            {{0,8},{8,16,1},{24,8}},sizeof(Import));
        static auto push=symbol<void(void*,Object)>(
            "?auto_construct_object@LuaType@RC@@YAXAEBVLua@LuaMadeSimple@2@PEAVUObject@Unreal@2@@Z");
        Lua lua(state,2);
        static auto library=find(L"/Script/Engine.Default__KismetRenderingLibrary");
        static auto worldType=find(L"/Script/Engine.World");
        auto world=instance(lua,worldType);
        if (!world || !library) return 0;
        auto png=unpack(lua.string());
        Import args{world,Array::borrow(png),nullptr};
        import.call(library,import.fn,&args);
        if (!args.result) return 0;
        push(lua.storage,args.result);
        return 1;
    } catch (...) { return 0; }
}

extern "C" __declspec(dllexport) int import_section(lua_State* state) noexcept {
    try {
        static const Function create(L"/Script/ProceduralMeshComponent.ProceduralMeshComponent:CreateMeshSection",
            {{0,4},{8,16,24},{24,16,4},{40,16,24},{56,16,16},{72,16,4},{88,16,32},{104,1}},sizeof(Section));
        Lua lua(state,6);
        static auto meshType=find(L"/Script/ProceduralMeshComponent.ProceduralMeshComponent");
        auto component=instance(lua,meshType);
        if (!component) return 0;
        const auto layer=lua.number(),solid=lua.number();
        if (layer<0 || layer>1023 || (solid!=0 && solid!=1)) return 0;
        const auto verts=records<bg::Surface::Vertex>(unpack(lua.string()));
        const auto indices=records<uint32_t>(unpack(lua.string()));
        const auto instances=records<Transform>(unpack(lua.string()));
        Batch batch(verts,indices,instances);
        Section args{static_cast<int32_t>(layer),Array::borrow(batch.positions),Array::borrow(batch.triangles),
                     Array::borrow(batch.normals),Array::borrow(batch.uvs),{},Array::borrow(batch.tangents),solid!=0};
        create.call(component,create.fn,&args);
        return lua.result(batch.positions.size());
    } catch (...) { return 0; }
}
