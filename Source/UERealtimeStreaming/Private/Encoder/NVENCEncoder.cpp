#include "Encoder/NVENCEncoder.h"
#include "HAL/PlatformProcess.h"

#if PLATFORM_WINDOWS && WITH_NVIDIA_NVENC
#include "Windows/AllowWindowsPlatformTypes.h"
#include <d3d11.h>
#include <nvEncodeAPI.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

struct FNVENCEncoder::FImpl
{
#if PLATFORM_WINDOWS && WITH_NVIDIA_NVENC
    void* LibraryHandle = nullptr;
    NV_ENCODE_API_FUNCTION_LIST API = {};
    void* Encoder = nullptr;
    NV_ENC_OUTPUT_PTR Bitstream = nullptr;
    NV_ENC_REGISTERED_PTR RegisteredResource = nullptr;
    int32 Width = 0;
    int32 Height = 0;
    uint32 FrameIndex = 0;
#endif
};

FNVENCEncoder::FNVENCEncoder() : Impl(MakeUnique<FImpl>()) {}
FNVENCEncoder::~FNVENCEncoder() { Shutdown(); }

bool FNVENCEncoder::IsCompiledIn()
{
#if PLATFORM_WINDOWS && WITH_NVIDIA_NVENC
    return true;
#else
    return false;
#endif
}

bool FNVENCEncoder::Initialize(ID3D11Device* Device, ID3D11Texture2D* NV12Texture, const FRealtimeStreamConfig& StreamConfig, FString& OutError)
{
#if !(PLATFORM_WINDOWS && WITH_NVIDIA_NVENC)
    OutError = TEXT("NVENC support was not compiled. Copy nvEncodeAPI.h from NVIDIA Video Codec SDK into ThirdParty/NVENC/Include and rebuild.");
    return false;
#else
    Shutdown();
    Impl = MakeUnique<FImpl>();
    if (!Device || !NV12Texture)
    {
        OutError = TEXT("NVENC received an invalid D3D11 device or NV12 texture.");
        return false;
    }

    Impl->LibraryHandle = FPlatformProcess::GetDllHandle(TEXT("nvEncodeAPI64.dll"));
    if (!Impl->LibraryHandle)
    {
        OutError = TEXT("nvEncodeAPI64.dll was not found. Install a compatible NVIDIA display driver.");
        return false;
    }
    typedef NVENCSTATUS (NVENCAPI* FCreateInstance)(NV_ENCODE_API_FUNCTION_LIST*);
    FCreateInstance CreateInstance = reinterpret_cast<FCreateInstance>(FPlatformProcess::GetDllExport(Impl->LibraryHandle, TEXT("NvEncodeAPICreateInstance")));
    if (!CreateInstance)
    {
        OutError = TEXT("The NVIDIA driver does not export NvEncodeAPICreateInstance.");
        Shutdown();
        return false;
    }

    Impl->API.version = NV_ENCODE_API_FUNCTION_LIST_VER;
    NVENCSTATUS Status = CreateInstance(&Impl->API);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NvEncodeAPICreateInstance failed (%d). The SDK header may be newer than the installed driver."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }

    NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS OpenParams = {};
    OpenParams.version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER;
    OpenParams.deviceType = NV_ENC_DEVICE_TYPE_DIRECTX;
    OpenParams.device = Device;
    OpenParams.apiVersion = NVENCAPI_VERSION;
    Status = Impl->API.nvEncOpenEncodeSessionEx(&OpenParams, &Impl->Encoder);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC could not open a DirectX encode session (%d). Check GPU support and session limits."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }

    NV_ENC_PRESET_CONFIG Preset = {};
    Preset.version = NV_ENC_PRESET_CONFIG_VER;
    Preset.presetCfg.version = NV_ENC_CONFIG_VER;
    Status = Impl->API.nvEncGetEncodePresetConfigEx(
        Impl->Encoder, NV_ENC_CODEC_H264_GUID, NV_ENC_PRESET_P3_GUID,
        NV_ENC_TUNING_INFO_ULTRA_LOW_LATENCY, &Preset);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC low-latency preset is unavailable (%d)."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }

    NV_ENC_CONFIG EncodeConfig = Preset.presetCfg;
    EncodeConfig.version = NV_ENC_CONFIG_VER;
    EncodeConfig.profileGUID = NV_ENC_H264_PROFILE_HIGH_GUID;
    EncodeConfig.gopLength = StreamConfig.GOP;
    EncodeConfig.frameIntervalP = 1; // No B frames.
    EncodeConfig.rcParams.rateControlMode = NV_ENC_PARAMS_RC_CBR;
    EncodeConfig.rcParams.averageBitRate = StreamConfig.Bitrate;
    EncodeConfig.rcParams.maxBitRate = StreamConfig.Bitrate;
    EncodeConfig.rcParams.vbvBufferSize = FMath::Max(1, StreamConfig.Bitrate / StreamConfig.FPS);
    EncodeConfig.rcParams.vbvInitialDelay = EncodeConfig.rcParams.vbvBufferSize;
    EncodeConfig.rcParams.enableLookahead = 0;
    EncodeConfig.rcParams.enableAQ = 0;
    EncodeConfig.encodeCodecConfig.h264Config.idrPeriod = StreamConfig.GOP;
    EncodeConfig.encodeCodecConfig.h264Config.repeatSPSPPS = 1;
    EncodeConfig.encodeCodecConfig.h264Config.outputAUD = 1;

    NV_ENC_INITIALIZE_PARAMS InitParams = {};
    InitParams.version = NV_ENC_INITIALIZE_PARAMS_VER;
    InitParams.encodeGUID = NV_ENC_CODEC_H264_GUID;
    InitParams.presetGUID = NV_ENC_PRESET_P3_GUID;
    InitParams.encodeWidth = StreamConfig.Width;
    InitParams.encodeHeight = StreamConfig.Height;
    InitParams.darWidth = StreamConfig.Width;
    InitParams.darHeight = StreamConfig.Height;
    InitParams.frameRateNum = StreamConfig.FPS;
    InitParams.frameRateDen = 1;
    InitParams.enablePTD = 1;
    InitParams.tuningInfo = NV_ENC_TUNING_INFO_ULTRA_LOW_LATENCY;
    InitParams.encodeConfig = &EncodeConfig;
    InitParams.maxEncodeWidth = StreamConfig.Width;
    InitParams.maxEncodeHeight = StreamConfig.Height;
    Status = Impl->API.nvEncInitializeEncoder(Impl->Encoder, &InitParams);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC initialization failed (%d)."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }

    NV_ENC_CREATE_BITSTREAM_BUFFER CreateBitstream = {};
    CreateBitstream.version = NV_ENC_CREATE_BITSTREAM_BUFFER_VER;
    Status = Impl->API.nvEncCreateBitstreamBuffer(Impl->Encoder, &CreateBitstream);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC bitstream allocation failed (%d)."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }
    Impl->Bitstream = CreateBitstream.bitstreamBuffer;

    NV_ENC_REGISTER_RESOURCE Register = {};
    Register.version = NV_ENC_REGISTER_RESOURCE_VER;
    Register.resourceType = NV_ENC_INPUT_RESOURCE_TYPE_DIRECTX;
    Register.resourceToRegister = NV12Texture;
    Register.width = StreamConfig.Width;
    Register.height = StreamConfig.Height;
    Register.pitch = 0;
    Register.bufferFormat = NV_ENC_BUFFER_FORMAT_NV12;
    Register.bufferUsage = NV_ENC_INPUT_IMAGE;
    Status = Impl->API.nvEncRegisterResource(Impl->Encoder, &Register);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC could not register the GPU NV12 texture (%d)."), static_cast<int32>(Status));
        Shutdown();
        return false;
    }
    Impl->RegisteredResource = Register.registeredResource;
    Impl->Width = StreamConfig.Width;
    Impl->Height = StreamConfig.Height;
    return true;
#endif
}

bool FNVENCEncoder::Encode(uint64 TimestampMs, bool bForceIDR, FEncodedVideoFrame& OutFrame, FString& OutError)
{
#if !(PLATFORM_WINDOWS && WITH_NVIDIA_NVENC)
    OutError = TEXT("NVENC support is unavailable in this build.");
    return false;
#else
    if (!Impl || !Impl->Encoder || !Impl->RegisteredResource || !Impl->Bitstream)
    {
        OutError = TEXT("NVENC is not initialized.");
        return false;
    }

    NV_ENC_MAP_INPUT_RESOURCE Map = {};
    Map.version = NV_ENC_MAP_INPUT_RESOURCE_VER;
    Map.registeredResource = Impl->RegisteredResource;
    NVENCSTATUS Status = Impl->API.nvEncMapInputResource(Impl->Encoder, &Map);
    if (Status != NV_ENC_SUCCESS)
    {
        OutError = FString::Printf(TEXT("NVENC input mapping failed (%d)."), static_cast<int32>(Status));
        return false;
    }

    NV_ENC_PIC_PARAMS Picture = {};
    Picture.version = NV_ENC_PIC_PARAMS_VER;
    Picture.inputBuffer = Map.mappedResource;
    Picture.bufferFmt = Map.mappedBufferFmt;
    Picture.inputWidth = Impl->Width;
    Picture.inputHeight = Impl->Height;
    Picture.outputBitstream = Impl->Bitstream;
    Picture.pictureStruct = NV_ENC_PIC_STRUCT_FRAME;
    Picture.inputTimeStamp = TimestampMs;
    ++Impl->FrameIndex;
    if (bForceIDR)
    {
        Picture.encodePicFlags = NV_ENC_PIC_FLAG_FORCEIDR | NV_ENC_PIC_FLAG_OUTPUT_SPSPPS;
    }

    Status = Impl->API.nvEncEncodePicture(Impl->Encoder, &Picture);
    if (Status != NV_ENC_SUCCESS)
    {
        Impl->API.nvEncUnmapInputResource(Impl->Encoder, Map.mappedResource);
        OutError = FString::Printf(TEXT("NVENC frame encode failed (%d)."), static_cast<int32>(Status));
        return false;
    }

    NV_ENC_LOCK_BITSTREAM Lock = {};
    Lock.version = NV_ENC_LOCK_BITSTREAM_VER;
    Lock.outputBitstream = Impl->Bitstream;
    Lock.doNotWait = 0;
    Status = Impl->API.nvEncLockBitstream(Impl->Encoder, &Lock);
    if (Status != NV_ENC_SUCCESS)
    {
        Impl->API.nvEncUnmapInputResource(Impl->Encoder, Map.mappedResource);
        OutError = FString::Printf(TEXT("NVENC bitstream lock failed (%d)."), static_cast<int32>(Status));
        return false;
    }

    OutFrame.Data.SetNumUninitialized(Lock.bitstreamSizeInBytes);
    FMemory::Memcpy(OutFrame.Data.GetData(), Lock.bitstreamBufferPtr, Lock.bitstreamSizeInBytes);
    OutFrame.TimestampMs = TimestampMs;
    OutFrame.bKeyFrame = Lock.pictureType == NV_ENC_PIC_TYPE_IDR || Lock.pictureType == NV_ENC_PIC_TYPE_I;

    Impl->API.nvEncUnlockBitstream(Impl->Encoder, Impl->Bitstream);
    Impl->API.nvEncUnmapInputResource(Impl->Encoder, Map.mappedResource);
    return OutFrame.Data.Num() > 0;
#endif
}

void FNVENCEncoder::Shutdown()
{
#if PLATFORM_WINDOWS && WITH_NVIDIA_NVENC
    if (Impl)
    {
        if (Impl->Encoder && Impl->RegisteredResource)
        {
            Impl->API.nvEncUnregisterResource(Impl->Encoder, Impl->RegisteredResource);
            Impl->RegisteredResource = nullptr;
        }
        if (Impl->Encoder && Impl->Bitstream)
        {
            Impl->API.nvEncDestroyBitstreamBuffer(Impl->Encoder, Impl->Bitstream);
            Impl->Bitstream = nullptr;
        }
        if (Impl->Encoder)
        {
            Impl->API.nvEncDestroyEncoder(Impl->Encoder);
            Impl->Encoder = nullptr;
        }
        if (Impl->LibraryHandle)
        {
            FPlatformProcess::FreeDllHandle(Impl->LibraryHandle);
            Impl->LibraryHandle = nullptr;
        }
    }
#endif
}
