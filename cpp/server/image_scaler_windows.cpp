#include "image_scaler.hpp"
#include "defines.hpp"
#include "safe_windows.h"

#include <objbase.h>
#include <ocidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>

namespace msrv {

namespace {

using Microsoft::WRL::ComPtr;

constexpr uint64_t MAX_PIXELS = 150 * 1000 * 1000;
constexpr float JPEG_QUALITY = 0.85f;

class ComScope
{
public:
    ComScope()
        : result_(::CoInitializeEx(nullptr, COINIT_MULTITHREADED))
    {
    }

    ~ComScope()
    {
        if (SUCCEEDED(result_))
            ::CoUninitialize();
    }

    bool isReady() const
    {
        // COM could be already initialized in another mode, which is fine as well
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }

private:
    HRESULT result_;

    MSRV_NO_COPY_AND_ASSIGN(ComScope);
};

struct Pixels
{
    UINT width = 0;
    UINT height = 0;
    UINT stride = 0;
    std::vector<uint8_t> data;
};

bool readPixels(IWICImagingFactory* factory, const std::vector<uint8_t>& data, int32_t size, Pixels* pixels)
{
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> converted;
    ComPtr<IWICBitmapScaler> scaler;
    UINT width = 0;
    UINT height = 0;

    if (FAILED(factory->CreateStream(&stream))
        || FAILED(stream->InitializeFromMemory(const_cast<uint8_t*>(data.data()), static_cast<DWORD>(data.size())))
        || FAILED(factory->CreateDecoderFromStream(
            stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))
        || FAILED(decoder->GetFrame(0, &frame))
        || FAILED(frame->GetSize(&width, &height)))
        return false;

    if (width == 0 || height == 0 || static_cast<uint64_t>(width) * height > MAX_PIXELS)
        return false;

    if (FAILED(::WICConvertBitmapSource(GUID_WICPixelFormat24bppBGR, frame.Get(), &converted)))
        return false;

    auto scale = std::min(1.0, static_cast<double>(size) / std::min(width, height));

    pixels->width = std::max(1u, static_cast<UINT>(width * scale + 0.5));
    pixels->height = std::max(1u, static_cast<UINT>(height * scale + 0.5));
    pixels->stride = (pixels->width * 3 + 3) & ~3u;
    pixels->data.resize(static_cast<size_t>(pixels->stride) * pixels->height);

    return SUCCEEDED(factory->CreateBitmapScaler(&scaler))
        && SUCCEEDED(scaler->Initialize(
            converted.Get(), pixels->width, pixels->height, WICBitmapInterpolationModeFant))
        && SUCCEEDED(scaler->CopyPixels(
            nullptr, pixels->stride, static_cast<UINT>(pixels->data.size()), pixels->data.data()));
}

bool writeJpeg(IWICImagingFactory* factory, Pixels* pixels, std::vector<uint8_t>* output)
{
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;

    if (FAILED(::CreateStreamOnHGlobal(nullptr, TRUE, &stream))
        || FAILED(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder))
        || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))
        || FAILED(encoder->CreateNewFrame(&frame, &options)))
        return false;

    wchar_t optionName[] = L"ImageQuality";
    PROPBAG2 option = {};
    option.pstrName = optionName;
    VARIANT value = {};
    value.vt = VT_R4;
    value.fltVal = JPEG_QUALITY;

    auto format = GUID_WICPixelFormat24bppBGR;

    if (FAILED(options->Write(1, &option, &value))
        || FAILED(frame->Initialize(options.Get()))
        || FAILED(frame->SetSize(pixels->width, pixels->height))
        || FAILED(frame->SetPixelFormat(&format))
        || !::IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)
        || FAILED(frame->WritePixels(
            pixels->height, pixels->stride, static_cast<UINT>(pixels->data.size()), pixels->data.data()))
        || FAILED(frame->Commit())
        || FAILED(encoder->Commit()))
        return false;

    STATSTG stats = {};
    LARGE_INTEGER start = {};
    ULONG bytesRead = 0;

    if (FAILED(stream->Stat(&stats, STATFLAG_NONAME)) || FAILED(stream->Seek(start, STREAM_SEEK_SET, nullptr)))
        return false;

    output->resize(static_cast<size_t>(stats.cbSize.QuadPart));

    return SUCCEEDED(stream->Read(output->data(), static_cast<ULONG>(output->size()), &bytesRead))
        && bytesRead == output->size();
}

}

ScaledImage scaleImage(const std::vector<uint8_t>& data, int32_t size)
{
    ScaledImage result;
    ComScope com;

    if (data.empty() || size <= 0 || !com.isReady())
        return result;

    ComPtr<IWICImagingFactory> factory;

    if (FAILED(::CoCreateInstance(
            CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        return result;

    Pixels pixels;

    if (!readPixels(factory.Get(), data, size, &pixels))
        return result;

    if (!writeJpeg(factory.Get(), &pixels, &result.data))
    {
        result.data.clear();
        return result;
    }

    result.status = isBlankImage(pixels.data.data(), pixels.width, pixels.height, pixels.stride)
        ? ScaleStatus::BLANK
        : ScaleStatus::SCALED;

    return result;
}

}
