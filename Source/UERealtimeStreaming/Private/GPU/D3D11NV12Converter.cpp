#include "GPU/D3D11NV12Converter.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <d3d11.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
    template<typename T> void SafeRelease(T*& Value)
    {
        if (Value)
        {
            Value->Release();
            Value = nullptr;
        }
    }

#if PLATFORM_WINDOWS
    DXGI_FORMAT GetTypedVideoInputFormat(DXGI_FORMAT InFormat)
    {
        switch (InFormat)
        {
        case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            return DXGI_FORMAT_R8G8B8A8_UNORM;
        default:
            return InFormat;
        }
    }
#endif
}

FD3D11NV12Converter::FD3D11NV12Converter() = default;
FD3D11NV12Converter::~FD3D11NV12Converter() { Shutdown(); }

bool FD3D11NV12Converter::Initialize(ID3D11Device* InDevice, int32 SourceWidth, int32 SourceHeight, int32 OutputWidth, int32 OutputHeight, FString& OutError)
{
#if !PLATFORM_WINDOWS
    OutError = TEXT("The NV12 converter is only available on Windows.");
    return false;
#else
    Shutdown();
    if (!InDevice || SourceWidth <= 0 || SourceHeight <= 0 || OutputWidth <= 0 || OutputHeight <= 0)
    {
        OutError = TEXT("Invalid D3D11 device or output dimensions.");
        return false;
    }

    Device = InDevice;
    Device->AddRef();
    Device->GetImmediateContext(&DeviceContext);
    Width = OutputWidth;
    Height = OutputHeight;
    InputWidth = SourceWidth;
    InputHeight = SourceHeight;

    HRESULT Hr = Device->QueryInterface(__uuidof(ID3D11VideoDevice), reinterpret_cast<void**>(&VideoDevice));
    if (FAILED(Hr) || !VideoDevice)
    {
        OutError = FString::Printf(TEXT("ID3D11VideoDevice is unavailable (0x%08x)."), static_cast<uint32>(Hr));
        Shutdown();
        return false;
    }
    Hr = DeviceContext->QueryInterface(__uuidof(ID3D11VideoContext), reinterpret_cast<void**>(&VideoContext));
    if (FAILED(Hr) || !VideoContext)
    {
        OutError = FString::Printf(TEXT("ID3D11VideoContext is unavailable (0x%08x)."), static_cast<uint32>(Hr));
        Shutdown();
        return false;
    }

    D3D11_VIDEO_PROCESSOR_CONTENT_DESC Desc = {};
    Desc.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    Desc.InputWidth = SourceWidth;
    Desc.InputHeight = SourceHeight;
    Desc.OutputWidth = Width;
    Desc.OutputHeight = Height;
    Desc.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
    Desc.InputFrameRate.Numerator = 60;
    Desc.InputFrameRate.Denominator = 1;
    Desc.OutputFrameRate = Desc.InputFrameRate;

    Hr = VideoDevice->CreateVideoProcessorEnumerator(&Desc, &Enumerator);
    if (FAILED(Hr))
    {
        OutError = FString::Printf(TEXT("CreateVideoProcessorEnumerator failed (0x%08x)."), static_cast<uint32>(Hr));
        Shutdown();
        return false;
    }
    Hr = VideoDevice->CreateVideoProcessor(Enumerator, 0, &Processor);
    if (FAILED(Hr))
    {
        OutError = FString::Printf(TEXT("CreateVideoProcessor failed (0x%08x)."), static_cast<uint32>(Hr));
        Shutdown();
        return false;
    }

    D3D11_TEXTURE2D_DESC TextureDesc = {};
    TextureDesc.Width = Width;
    TextureDesc.Height = Height;
    TextureDesc.MipLevels = 1;
    TextureDesc.ArraySize = 1;
    TextureDesc.Format = DXGI_FORMAT_NV12;
    TextureDesc.SampleDesc.Count = 1;
    TextureDesc.Usage = D3D11_USAGE_DEFAULT;
    TextureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Hr = Device->CreateTexture2D(&TextureDesc, nullptr, &OutputTexture);
    if (FAILED(Hr))
    {
        OutError = FString::Printf(TEXT("Creating the GPU NV12 texture failed (0x%08x)."), static_cast<uint32>(Hr));
        Shutdown();
        return false;
    }
    return true;
#endif
}

bool FD3D11NV12Converter::Convert(ID3D11Texture2D* SourceTexture, FString& OutError)
{
#if !PLATFORM_WINDOWS
    OutError = TEXT("The NV12 converter is only available on Windows.");
    return false;
#else
    if (!SourceTexture || !VideoDevice || !VideoContext || !Enumerator || !Processor || !OutputTexture)
    {
        OutError = TEXT("The D3D11 NV12 converter is not initialized.");
        return false;
    }

    D3D11_TEXTURE2D_DESC SourceDesc = {};
    SourceTexture->GetDesc(&SourceDesc);
    if (SourceDesc.SampleDesc.Count != 1)
    {
        OutError = TEXT("Multisampled RenderTargets are not supported; resolve the target before streaming.");
        return false;
    }

    const DXGI_FORMAT TypedInputFormat = GetTypedVideoInputFormat(SourceDesc.Format);
    UINT FormatSupport = 0;
    HRESULT Hr = Enumerator->CheckVideoProcessorFormat(TypedInputFormat, &FormatSupport);
    if (FAILED(Hr) || (FormatSupport & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) == 0)
    {
        OutError = FString::Printf(
            TEXT("The D3D11 video processor does not support RenderTarget DXGI format %u (typed format %u, support 0x%08x, HRESULT 0x%08x). Use an RGBA8/BGRA8 RenderTarget."),
            static_cast<uint32>(SourceDesc.Format), static_cast<uint32>(TypedInputFormat),
            FormatSupport, static_cast<uint32>(Hr));
        return false;
    }

    if (!InputTexture || InputTextureFormat != static_cast<uint32>(TypedInputFormat))
    {
        SafeRelease(InputView);
        SafeRelease(InputTexture);

        D3D11_TEXTURE2D_DESC InputTextureDesc = {};
        InputTextureDesc.Width = SourceDesc.Width;
        InputTextureDesc.Height = SourceDesc.Height;
        InputTextureDesc.MipLevels = 1;
        InputTextureDesc.ArraySize = 1;
        InputTextureDesc.Format = TypedInputFormat;
        InputTextureDesc.SampleDesc.Count = 1;
        InputTextureDesc.Usage = D3D11_USAGE_DEFAULT;
        InputTextureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        Hr = Device->CreateTexture2D(&InputTextureDesc, nullptr, &InputTexture);
        if (FAILED(Hr))
        {
            OutError = FString::Printf(
                TEXT("Creating the typed D3D11 video input texture failed (source format %u, typed format %u, HRESULT 0x%08x)."),
                static_cast<uint32>(SourceDesc.Format), static_cast<uint32>(TypedInputFormat), static_cast<uint32>(Hr));
            return false;
        }

        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC InputDesc = {};
        InputDesc.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        InputDesc.Texture2D.MipSlice = 0;
        InputDesc.Texture2D.ArraySlice = 0;
        Hr = VideoDevice->CreateVideoProcessorInputView(InputTexture, Enumerator, &InputDesc, &InputView);
        if (FAILED(Hr))
        {
            SafeRelease(InputTexture);
            OutError = FString::Printf(
                TEXT("Creating the typed D3D11 video processor input view failed (format %u, HRESULT 0x%08x)."),
                static_cast<uint32>(TypedInputFormat), static_cast<uint32>(Hr));
            return false;
        }
        InputTextureFormat = static_cast<uint32>(TypedInputFormat);
    }

    // UE may expose its RenderTarget as a typeless/sRGB resource. Copying into a
    // typed texture in the same DXGI format family keeps the path entirely on GPU
    // and gives the video processor a resource with unambiguous view semantics.
    DeviceContext->CopySubresourceRegion(InputTexture, 0, 0, 0, 0, SourceTexture, 0, nullptr);

    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC OutputDesc = {};
    OutputDesc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
    ID3D11VideoProcessorOutputView* OutputView = nullptr;
    Hr = VideoDevice->CreateVideoProcessorOutputView(OutputTexture, Enumerator, &OutputDesc, &OutputView);
    if (FAILED(Hr))
    {
        OutError = FString::Printf(TEXT("Creating the NV12 output view failed (0x%08x)."), static_cast<uint32>(Hr));
        return false;
    }

    RECT SourceRect = { 0, 0, static_cast<LONG>(SourceDesc.Width), static_cast<LONG>(SourceDesc.Height) };
    RECT DestRect = { 0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height) };
    VideoContext->VideoProcessorSetStreamFrameFormat(Processor, 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
    VideoContext->VideoProcessorSetStreamSourceRect(Processor, 0, true, &SourceRect);
    VideoContext->VideoProcessorSetStreamDestRect(Processor, 0, true, &DestRect);
    VideoContext->VideoProcessorSetOutputTargetRect(Processor, true, &DestRect);

    D3D11_VIDEO_PROCESSOR_STREAM Stream = {};
    Stream.Enable = true;
    Stream.pInputSurface = InputView;
    Hr = VideoContext->VideoProcessorBlt(Processor, OutputView, 0, 1, &Stream);
    OutputView->Release();
    if (FAILED(Hr))
    {
        OutError = FString::Printf(TEXT("GPU BGRA-to-NV12 conversion failed (0x%08x)."), static_cast<uint32>(Hr));
        return false;
    }
    return true;
#endif
}

void FD3D11NV12Converter::Shutdown()
{
#if PLATFORM_WINDOWS
    SafeRelease(OutputTexture);
    SafeRelease(InputView);
    SafeRelease(InputTexture);
    SafeRelease(Processor);
    SafeRelease(Enumerator);
    SafeRelease(VideoContext);
    SafeRelease(VideoDevice);
    SafeRelease(DeviceContext);
    SafeRelease(Device);
#endif
    InputTextureFormat = 0;
    Width = Height = InputWidth = InputHeight = 0;
}
