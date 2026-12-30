#include "png.hpp"
#include <stdexcept>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace bg {
namespace {
void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Image conversion failed: "+std::to_string(hr));
}
struct Apartment {
    Apartment() { check(CoInitializeEx(nullptr,COINIT_MULTITHREADED)); }
    ~Apartment() { CoUninitialize(); }
};
}

std::vector<uint8_t> png(const Texture& image,bool alpha) {
    using Microsoft::WRL::ComPtr;
    thread_local Apartment apartment;
    if (!image.width || !image.height || image.width>4096 || image.height>4096 ||
        image.rgba.size()!=size_t(image.width)*image.height*4)
        throw std::runtime_error("Unexpected texture dimensions");
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf())));
    ComPtr<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr,TRUE,&stream));
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder));
    check(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame,nullptr));
    check(frame->Initialize(nullptr));
    check(frame->SetSize(image.width,image.height));
    const auto expected=alpha?GUID_WICPixelFormat32bppBGRA:GUID_WICPixelFormat24bppBGR;
    WICPixelFormatGUID format=expected;
    check(frame->SetPixelFormat(&format));
    if (format!=expected) throw std::runtime_error("Unsupported PNG format");
    // Most arena texture alpha channels are material masks, not opacity.
    const unsigned channels=alpha?4:3;
    std::vector<uint8_t> bgr(image.width*image.height*channels);
    for (size_t i=0;i<bgr.size()/channels;i++) {
        for (size_t c=0;c<3;c++) bgr[channels*i+c]=image.rgba[4*i+2-c];
        if (alpha) bgr[4*i+3]=image.rgba[4*i+3];
    }
    check(frame->WritePixels(image.height,image.width*channels,static_cast<UINT>(bgr.size()),bgr.data()));
    check(frame->Commit());
    check(encoder->Commit());
    STATSTG st{};
    check(stream->Stat(&st,STATFLAG_NONAME));
    if (!st.cbSize.QuadPart || st.cbSize.QuadPart>=16777216) throw std::runtime_error("Bad PNG length");
    std::vector<uint8_t> bytes(st.cbSize.LowPart);
    check(stream->Seek({},STREAM_SEEK_SET,nullptr));
    ULONG got=0;
    check(stream->Read(bytes.data(),st.cbSize.LowPart,&got));
    if (got!=bytes.size()) throw std::runtime_error("Short PNG stream");
    return bytes;
}
}
