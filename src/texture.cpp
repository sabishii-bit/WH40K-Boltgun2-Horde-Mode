#include "texture.hpp"
#include "package.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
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

    Texture unpack(Bytes source,UINT w,UINT h,DXGI_FORMAT format,UINT pitch,UINT maxSide) {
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
        // A few non-streaming textures only have one large mip.
        const auto longest=std::max(w,h);
        // Keep the single-mip 728 x 424 Horde loading card at native size.
        if (longest>std::max(640u,maxSide) && !(w==728 && h==424)) {
            desc.Width=w=std::max(1u,(w*maxSide+longest/2)/longest);
            desc.Height=h=std::max(1u,(h*maxSide+longest/2)/longest);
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

Texture decode(Bytes data,UINT width,UINT height,std::string_view pixelFormat,UINT maxSide) {
    if (pixelFormat=="PF_G8") {
        // The industrial trim pack includes one grayscale mask. Match UE's
        // grayscale sampler instead of assuming a block-compressed image.
        check(data.size()==size_t(width)*height);
        Texture result{width,height,std::vector<uint8_t>(data.size()*4,255)};
        for (size_t i=0;i<data.size();++i)
            result.rgba[i*4]=result.rgba[i*4+1]=result.rgba[i*4+2]=data[i];
        return result;
    }
    DXGI_FORMAT format;
    UINT block=16;
    if (pixelFormat=="PF_DXT1") { format=DXGI_FORMAT_BC1_UNORM; block=8; }
    else if (pixelFormat=="PF_DXT5") format=DXGI_FORMAT_BC3_UNORM;
    else if (pixelFormat=="PF_BC5") format=DXGI_FORMAT_BC5_UNORM;
    else if (pixelFormat=="PF_BC7") format=DXGI_FORMAT_BC7_UNORM;
    else if (pixelFormat=="PF_B8G8R8A8") { format=DXGI_FORMAT_B8G8R8A8_UNORM; block=0; }
    else throw std::runtime_error("Unsupported color format "+std::string(pixelFormat));
    const auto pitch=block ? ((width+3)/4)*block : width*4;
    check(data.size()==pitch*(block ? (height+3)/4 : height));
    thread_local Decoder decoder;
    auto result=decoder.unpack(data,width,height,format,pitch,maxSide);
    if (format==DXGI_FORMAT_BC5_UNORM) {
        // BC5 stores only tangent-space X and Y. The imported RGB texture
        // also needs a positive Z component for three-channel normal samplers.
        auto& v=result.rgba;
        for (size_t i=0;i<v.size();i+=4) {
            const auto x=v[i]/127.5f-1, y=v[i+1]/127.5f-1;
            const auto z=std::sqrt(std::max(0.f,1-x*x-y*y));
            v[i+2]=static_cast<uint8_t>(std::lround((1+z)*127.5f));
        }
    }
    return result;
}
} // namespace

Texture read_texture(const Pak& pak,const std::string& fullPath,uint32_t maxSide) {
    check(maxSide && maxSide<=4096);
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
        if (std::max(w,h)>maxSide && mip+1<mips) continue;
        check(std::max(w,h)<=4096);
        if (flags==0x48) return decode(d.subspan(start,bytes),w,h,format,maxSide);
        const auto bulk=fullPath.substr(0,fullPath.size()-7)+".ubulk";
        const auto* entry=pak.find(bulk);
        if (!entry) throw std::runtime_error("Missing texture data "+bulk);
        check(offset<=entry->size && bytes<=entry->size-offset);
        const auto payload=pak.read(*entry);
        return decode(Bytes(payload).subspan(offset,bytes),w,h,format,maxSide);
    }
    throw std::runtime_error("No cooked texture mip in "+fullPath);
}

void encode_data_texture(Texture& image,bool repackMask) {
    static const auto srgb=[] {
        std::array<uint8_t,256> table{};
        for (size_t i=0;i<table.size();++i) {
            const double v=double(i)/255;
            const double encoded=v<=.0031308 ? v*12.92 : 1.055*std::pow(v,1/2.4)-.055;
            table[i]=static_cast<uint8_t>(std::lround(255*encoded));
        }
        return table;
    }();
    auto& pixels=image.rgba;
    check(pixels.size()%4==0);
    for (size_t i=0;i<pixels.size();i+=4) {
        // UE4 roughness/emission/occlusion -> UE5 occlusion/emission/height.
        // UE5 T_Flat_oeh uses 1 as its neutral height.
        if (repackMask) {
            pixels[i]=pixels[i+2];
            pixels[i+2]=255;
        }
        for (size_t j=0;j<3;++j) pixels[i+j]=srgb[pixels[i+j]];
    }
}
} // namespace bg
