#include "texture.hpp"
#include "package.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace bg {
namespace {
using Microsoft::WRL::ComPtr;
void check(bool ok) {
    if (!ok) throw std::runtime_error("Unsupported cooked Texture2D layout");
}
void verify(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Direct3D texture decode failed ("+std::to_string(hr)+")");
}

// Load only the system libraries and keep them alive until the COM objects
// are released. WARP decodes BC blocks in software without a display or GPU.
struct Library {
    HMODULE module;
    explicit Library(const wchar_t* name)
        : module(LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (!module) throw std::runtime_error("Missing Windows Direct3D component");
    }
    Library(const Library&)=delete;
    Library& operator=(const Library&)=delete;
    ~Library() { FreeLibrary(module); }
    template<class T> T symbol(const char* name) const {
        const auto address=GetProcAddress(module,name);
        if (!address) throw std::runtime_error(std::string("Missing Windows API ")+name);
        return std::bit_cast<T>(address);
    }
};

class Decoder {
    Library d3d{L"d3d11.dll"};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11ComputeShader> shader;
public:
    Decoder() {
        auto create=d3d.symbol<decltype(&D3D11CreateDevice)>("D3D11CreateDevice");
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        verify(create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,
                      device.GetAddressOf(),nullptr,context.GetAddressOf()));
        Library compiler(L"d3dcompiler_47.dll");
        auto compile=compiler.symbol<decltype(&D3DCompile)>("D3DCompile");
        // UNORM views preserve the stored color encoding. No sRGB transfer or filtering.
        constexpr char code[] =
            "Texture2D<float4> inputMap : register(t0);"
            "RWTexture2D<unorm float4> outputMap : register(u0);"
            "[numthreads(8,8,1)] void main(uint3 p:SV_DispatchThreadID){"
            "uint w,h,ow,oh; inputMap.GetDimensions(w,h); outputMap.GetDimensions(ow,oh);"
            "if(p.x>=ow || p.y>=oh) return;"
            "uint2 source=(2*p.xy+1)*uint2(w,h)/uint2(2*ow,2*oh);"
            "outputMap[p.xy]=inputMap.Load(int3(source,0));}";
        ComPtr<ID3DBlob> compiled;
        verify(compile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,
                       compiled.GetAddressOf(),nullptr));
        verify(device->CreateComputeShader(compiled->GetBufferPointer(),compiled->GetBufferSize(),
                                           nullptr,shader.GetAddressOf()));
    }

    Texture unpack(Bytes source,UINT w,UINT h,DXGI_FORMAT format,UINT pitch) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;
        desc.Height=h;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=format;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA initial{source.data(),pitch,0};
        ComPtr<ID3D11Texture2D> input,output,cpu;
        ComPtr<ID3D11ShaderResourceView> view;
        ComPtr<ID3D11UnorderedAccessView> target;
        verify(device->CreateTexture2D(&desc,&initial,input.GetAddressOf()));
        verify(device->CreateShaderResourceView(input.Get(),nullptr,view.GetAddressOf()));
        // A few non-streaming textures have only one, larger-than-256 mip.
        const auto longest=std::max(w,h);
        // Keep the single-mip 728 x 424 Horde loading card at native size.
        if (longest>640 && !(w==728 && h==424)) {
            desc.Width=w=std::max(1u,(w*256+longest/2)/longest);
            desc.Height=h=std::max(1u,(h*256+longest/2)/longest);
        }
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage=D3D11_USAGE_DEFAULT;
        desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        verify(device->CreateTexture2D(&desc,nullptr,output.GetAddressOf()));
        verify(device->CreateUnorderedAccessView(output.Get(),nullptr,target.GetAddressOf()));
        desc.Usage=D3D11_USAGE_STAGING;
        desc.BindFlags=0;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        verify(device->CreateTexture2D(&desc,nullptr,cpu.GetAddressOf()));
        context->CSSetShader(shader.Get(),nullptr,0);
        context->CSSetShaderResources(0,1,view.GetAddressOf());
        context->CSSetUnorderedAccessViews(0,1,target.GetAddressOf(),nullptr);
        context->Dispatch((w+7)/8,(h+7)/8,1);
        context->ClearState();
        context->CopyResource(cpu.Get(),output.Get());
        Texture result{w,h,std::vector<uint8_t>(w*h*4)};
        D3D11_MAPPED_SUBRESOURCE data{};
        verify(context->Map(cpu.Get(),0,D3D11_MAP_READ,0,&data));
        for (UINT y=0;y<h;y++)
            std::memcpy(result.rgba.data()+4*y*w,static_cast<uint8_t*>(data.pData)+y*data.RowPitch,4*w);
        context->Unmap(cpu.Get(),0);
        return result;
    }
};

Texture decode(Bytes data,UINT width,UINT height,std::string_view pixelFormat) {
    DXGI_FORMAT format;
    UINT block=16;
    if (pixelFormat=="PF_DXT1") { format=DXGI_FORMAT_BC1_UNORM; block=8; }
    else if (pixelFormat=="PF_DXT5") format=DXGI_FORMAT_BC3_UNORM;
    else if (pixelFormat=="PF_BC7") format=DXGI_FORMAT_BC7_UNORM;
    else if (pixelFormat=="PF_B8G8R8A8") { format=DXGI_FORMAT_B8G8R8A8_UNORM; block=0; }
    else throw std::runtime_error("Unsupported color format "+std::string(pixelFormat));
    const auto pitch=block ? ((width+3)/4)*block : width*4;
    check(data.size()==pitch*(block ? (height+3)/4 : height));
    thread_local Decoder decoder;
    return decoder.unpack(data,width,height,format,pitch);
}
} // namespace

Texture read_texture(const Pak& pak,const std::string& fullPath) {
    check(fullPath.ends_with(".uasset"));
    Package package(pak,fullPath);
    int32_t id=1;
    while (id<=static_cast<int32_t>(package.count()) && package.type(id)!="Texture2D") ++id;
    check(id<=static_cast<int32_t>(package.count()));
    std::size_t end=0;
    package.properties(id,&end);
    const auto d=package.serial(id).subspan(end);
    // GUID flag, strip flags, cooked marker, pixel format FName, skip offset.
    check(read<uint32_t>(d)==0 && read<uint32_t>(d,8)==1 && read<uint32_t>(d,36)==1);
    const auto format=package.fname(d.subspan(12));
    const auto length=read<uint32_t>(d,40);
    check(length==format.size()+1 && 44+length<=d.size() &&
          std::memcmp(d.data()+44,format.c_str(),length)==0);
    std::size_t pos=44+length;
    const auto mips=read<uint32_t>(d,pos+4);
    check(mips && mips<=32);
    pos+=8;
    for (uint32_t mip=0;mip<mips;++mip) {
        // FTexture2DMipMap with the cooked marker and 32-bit FByteBulkData sizes.
        check(read<uint32_t>(d,pos)==1);
        const auto flags=read<uint32_t>(d,pos+4);
        const auto bytes=read<uint32_t>(d,pos+12);
        const auto offset=read<uint64_t>(d,pos+16);
        check((flags==0x10501 || flags==0x48) && bytes && read<uint32_t>(d,pos+8)==bytes);
        const auto start=pos+24;
        pos=start+(flags==0x48 ? bytes : 0);
        const auto w=read<uint32_t>(d,pos),h=read<uint32_t>(d,pos+4);
        check(w && h && w<=16384 && h<=16384 && read<uint32_t>(d,pos+8)==1);
        pos+=12;
        if (std::max(w,h)>256 && mip+1<mips) continue;
        check(std::max(w,h)<=4096);
        if (flags==0x48) return decode(d.subspan(start,bytes),w,h,format);
        const auto bulk=fullPath.substr(0,fullPath.size()-7)+".ubulk";
        for (const auto& entry:pak.files()) if (entry.path==bulk) {
            check(offset<=entry.size && bytes<=entry.size-offset);
            const auto payload=pak.read(entry);
            return decode(Bytes(payload).subspan(offset,bytes),w,h,format);
        }
        throw std::runtime_error("Missing texture data "+bulk);
    }
    throw std::runtime_error("No cooked color mip <= 256 pixels in "+fullPath);
}
} // namespace bg
