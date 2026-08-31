#include "Media/ZLMAdapter.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

namespace
{
#if PLATFORM_WINDOWS
    typedef void (__cdecl* FMkEnvInit2)(int, int, int, const char*, int, int, const char*, int, const char*, const char*);
    typedef void (__cdecl* FMkStopAllServer)();
    typedef uint16 (__cdecl* FMkRtspServerStart)(uint16, int);
    typedef void* (__cdecl* FMkMediaCreate)(const char*, const char*, const char*, float, int, int);
    typedef void (__cdecl* FMkMediaRelease)(void*);
    typedef int (__cdecl* FMkMediaInitVideo)(void*, int, int, int, float, int);
    typedef void (__cdecl* FMkMediaInitComplete)(void*);
    typedef int (__cdecl* FMkMediaInputH264)(void*, const void*, int, uint64, uint64);
    typedef int (__cdecl* FMkMediaReaderCount)(void*);
#endif
}

struct FZLMRuntime::FImpl
{
    void* DllHandle = nullptr;
    int32 BoundPort = 0;
#if PLATFORM_WINDOWS
    FMkEnvInit2 EnvInit2 = nullptr;
    FMkStopAllServer StopAllServer = nullptr;
    FMkRtspServerStart RtspServerStart = nullptr;
    FMkMediaCreate MediaCreate = nullptr;
    FMkMediaRelease MediaRelease = nullptr;
    FMkMediaInitVideo MediaInitVideo = nullptr;
    FMkMediaInitComplete MediaInitComplete = nullptr;
    FMkMediaInputH264 MediaInputH264 = nullptr;
    FMkMediaReaderCount MediaReaderCount = nullptr;
#endif
};

FZLMRuntime::FZLMRuntime() : Impl(MakeUnique<FImpl>()) {}
FZLMRuntime::~FZLMRuntime() { Shutdown(); }

bool FZLMRuntime::Initialize(int32 Port, int32 ThreadCount, bool bWriteLog, const FString& IniPath, FString& OutError)
{
#if !(PLATFORM_WINDOWS && WITH_ZLMEDIAKIT)
    OutError = TEXT("ZLMediaKit support was not compiled. Put mk_api.dll and all of its dependent DLLs in ThirdParty/ZLMediaKit/Bin/Win64 and rebuild.");
    return false;
#else
    Shutdown();
    Impl = MakeUnique<FImpl>();

    TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UERealtimeStreaming"));
    FString DllPath = Plugin.IsValid()
        ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("ThirdParty/ZLMediaKit/Bin/Win64/mk_api.dll"))
        : FPaths::Combine(FPlatformProcess::BaseDir(), TEXT("mk_api.dll"));
    // Build.cs stages runtime DLLs beside the executable in packaged games.
    if (!IFileManager::Get().FileExists(*DllPath))
    {
        DllPath = FPaths::Combine(FPlatformProcess::BaseDir(), TEXT("mk_api.dll"));
    }
    Impl->DllHandle = FPlatformProcess::GetDllHandle(*DllPath);
    if (!Impl->DllHandle)
    {
        OutError = FString::Printf(TEXT("Unable to load ZLMediaKit '%s'. Check dependent DLLs with Dependencies.exe."), *DllPath);
        return false;
    }

#define LOAD_ZLM(Name, Type, ExportName) \
    Impl->Name = reinterpret_cast<Type>(FPlatformProcess::GetDllExport(Impl->DllHandle, ANSI_TO_TCHAR(ExportName))); \
    if (!Impl->Name) { OutError = FString::Printf(TEXT("ZLMediaKit DLL is missing export: %s"), ANSI_TO_TCHAR(ExportName)); Shutdown(); return false; }
    LOAD_ZLM(EnvInit2, FMkEnvInit2, "mk_env_init2");
    LOAD_ZLM(StopAllServer, FMkStopAllServer, "mk_stop_all_server");
    LOAD_ZLM(RtspServerStart, FMkRtspServerStart, "mk_rtsp_server_start");
    LOAD_ZLM(MediaCreate, FMkMediaCreate, "mk_media_create");
    LOAD_ZLM(MediaRelease, FMkMediaRelease, "mk_media_release");
    LOAD_ZLM(MediaInitVideo, FMkMediaInitVideo, "mk_media_init_video");
    LOAD_ZLM(MediaInitComplete, FMkMediaInitComplete, "mk_media_init_complete");
    LOAD_ZLM(MediaInputH264, FMkMediaInputH264, "mk_media_input_h264");
    LOAD_ZLM(MediaReaderCount, FMkMediaReaderCount, "mk_media_total_reader_count");
#undef LOAD_ZLM

    FString FullIniPath;
    if (!IniPath.IsEmpty())
    {
        FullIniPath = FPaths::ConvertRelativePathToFull(IniPath);
    }
    else if (Plugin.IsValid())
    {
        const FString DefaultIniPath = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Config/ZLMediaKit.ini"));
        if (IFileManager::Get().FileExists(*DefaultIniPath))
        {
            FullIniPath = FPaths::ConvertRelativePathToFull(DefaultIniPath);
        }
    }
    if (FullIniPath.IsEmpty())
    {
        const FString StagedIniPath = FPaths::Combine(FPlatformProcess::BaseDir(), TEXT("UERealtimeStreaming_ZLMediaKit.ini"));
        if (IFileManager::Get().FileExists(*StagedIniPath))
        {
            FullIniPath = FPaths::ConvertRelativePathToFull(StagedIniPath);
        }
    }
    FTCHARToUTF8 IniUtf8(*FullIniPath);
    const char* IniValue = FullIniPath.IsEmpty() ? nullptr : IniUtf8.Get();
    const FString ZLMLogDirectory = bWriteLog ? FPaths::Combine(FPaths::ProjectLogDir(), TEXT("ZLMediaKit")) : FString();
    if (bWriteLog)
    {
        IFileManager::Get().MakeDirectory(*ZLMLogDirectory, true);
    }
    FTCHARToUTF8 LogUtf8(*ZLMLogDirectory);
    const int32 LogMask = bWriteLog ? 3 : 1; // console + optional file
    Impl->EnvInit2(FMath::Max(1, ThreadCount), 1, LogMask, bWriteLog ? LogUtf8.Get() : nullptr, bWriteLog ? 7 : 0,
        FullIniPath.IsEmpty() ? 0 : 1, IniValue, 0, nullptr, nullptr);
    Impl->BoundPort = Impl->RtspServerStart(static_cast<uint16>(Port), 0);
    if (Impl->BoundPort == 0)
    {
        OutError = FString::Printf(TEXT("ZLMediaKit could not bind RTSP port %d."), Port);
        Shutdown();
        return false;
    }
    return true;
#endif
}

void FZLMRuntime::Shutdown()
{
#if PLATFORM_WINDOWS
    if (Impl && Impl->DllHandle)
    {
        if (Impl->StopAllServer)
        {
            Impl->StopAllServer();
        }
        FPlatformProcess::FreeDllHandle(Impl->DllHandle);
        Impl->DllHandle = nullptr;
    }
#endif
    if (Impl)
    {
        Impl->BoundPort = 0;
    }
}

bool FZLMRuntime::IsReady() const { return Impl && Impl->DllHandle && Impl->BoundPort > 0; }
int32 FZLMRuntime::GetPort() const { return Impl ? Impl->BoundPort : 0; }

TUniquePtr<FZLMediaSource> FZLMRuntime::CreateMediaSource(
    const FRealtimeStreamConfig& Config,
    const FRealtimeStreamURLParts& URLParts,
    FString& OutError)
{
#if !(PLATFORM_WINDOWS && WITH_ZLMEDIAKIT)
    OutError = TEXT("ZLMediaKit support is unavailable in this build.");
    return nullptr;
#else
    if (!IsReady())
    {
        OutError = TEXT("The embedded RTSP server is not running.");
        return nullptr;
    }
    FTCHARToUTF8 AppUtf8(*URLParts.AppName);
    FTCHARToUTF8 StreamUtf8(*URLParts.StreamName);
    void* Media = Impl->MediaCreate("__defaultVhost__", AppUtf8.Get(), StreamUtf8.Get(), 0.0f, 0, 0);
    if (!Media)
    {
        OutError = TEXT("ZLMediaKit could not create the MediaSource.");
        return nullptr;
    }
    if (!Impl->MediaInitVideo(Media, 0, Config.Width, Config.Height, static_cast<float>(Config.FPS), Config.Bitrate))
    {
        Impl->MediaRelease(Media);
        OutError = TEXT("ZLMediaKit rejected the H.264 video track.");
        return nullptr;
    }
    Impl->MediaInitComplete(Media);
    return TUniquePtr<FZLMediaSource>(new FZLMediaSource(*this, Media));
#endif
}

FZLMediaSource::FZLMediaSource(FZLMRuntime& InRuntime, void* InMedia)
    : Runtime(InRuntime), Media(InMedia)
{
}

FZLMediaSource::~FZLMediaSource()
{
#if PLATFORM_WINDOWS && WITH_ZLMEDIAKIT
    if (Media && Runtime.Impl && Runtime.Impl->MediaRelease)
    {
        Runtime.Impl->MediaRelease(Media);
    }
#endif
    Media = nullptr;
}

bool FZLMediaSource::Push(const FEncodedVideoFrame& Frame, FString& OutError)
{
#if !(PLATFORM_WINDOWS && WITH_ZLMEDIAKIT)
    OutError = TEXT("ZLMediaKit support is unavailable in this build.");
    return false;
#else
    if (!Media || !Runtime.IsReady() || Frame.Data.Num() == 0)
    {
        OutError = TEXT("Invalid MediaSource or empty encoded frame.");
        return false;
    }
    if (!Runtime.Impl->MediaInputH264(Media, Frame.Data.GetData(), Frame.Data.Num(), Frame.TimestampMs, Frame.TimestampMs))
    {
        OutError = TEXT("ZLMediaKit rejected an H.264 Annex-B frame.");
        return false;
    }
    return true;
#endif
}

int32 FZLMediaSource::GetReaderCount() const
{
#if PLATFORM_WINDOWS && WITH_ZLMEDIAKIT
    return Media && Runtime.IsReady() ? Runtime.Impl->MediaReaderCount(Media) : 0;
#else
    return 0;
#endif
}
