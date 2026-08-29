#include "RealtimeStreamManager.h"
#include "RealtimeStreamingSettings.h"
#include "Stream/RealtimeStream.h"
#include "Media/ZLMAdapter.h"
#include "Encoder/NVENCEncoder.h"
#include "Engine/TextureRenderTarget2D.h"

FRealtimeStreamManager::FRealtimeStreamManager()
    : Runtime(MakeUnique<FZLMRuntime>())
{
}

FRealtimeStreamManager::~FRealtimeStreamManager()
{
    DestroyAllStreams();
}

bool FRealtimeStreamManager::EnsureServer(int32 RequestedPort, FString& OutError)
{
    if (Runtime->IsReady())
    {
        if (Runtime->GetPort() != RequestedPort)
        {
            OutError = FString::Printf(
                TEXT("The embedded RTSP server is already using port %d; all active stream URLs must use that port."),
                Runtime->GetPort());
            return false;
        }
        return true;
    }
    const URealtimeStreamingSettings* Settings = GetDefault<URealtimeStreamingSettings>();
    return Runtime->Initialize(RequestedPort, Settings->NetworkThreadCount,
        Settings->bWriteZLMLog, Settings->ZLMIniPath.FilePath, OutError);
}

bool FRealtimeStreamManager::CreateStream(UTextureRenderTarget2D* RenderTarget, const FRealtimeStreamConfig& Config, FString& OutError)
{
    if (!IsInGameThread())
    {
        OutError = TEXT("CreateStream must be called on the game thread.");
        return false;
    }
    if (!RenderTarget)
    {
        OutError = TEXT("RenderTarget is null.");
        return false;
    }
    if (!Config.Validate(OutError))
    {
        return false;
    }
    FRealtimeStreamURLParts URLParts;
    if (!ParseRealtimeStreamURL(Config.StreamURL, URLParts, OutError))
    {
        return false;
    }
    const FString StreamKey = URLParts.GetKey();
    if (Streams.Contains(StreamKey))
    {
        OutError = FString::Printf(TEXT("A stream for '%s' already exists."), *StreamKey);
        return false;
    }
    if (!FNVENCEncoder::IsCompiledIn())
    {
        OutError = TEXT("NVENC was not compiled into the plugin. See ThirdParty/README.md.");
        return false;
    }
    if (!EnsureServer(URLParts.Port, OutError))
    {
        return false;
    }

    TUniquePtr<FZLMediaSource> MediaSource = Runtime->CreateMediaSource(Config, URLParts, OutError);
    if (!MediaSource)
    {
        if (Streams.Num() == 0)
        {
            Runtime->Shutdown();
        }
        return false;
    }
    TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe> Stream = MakeShared<FRealtimeStream, ESPMode::ThreadSafe>(
        RenderTarget, Config, MoveTemp(MediaSource), URLParts.StreamName);
    const FRealtimeStreamStatus InitialStatus = Stream->GetStatus();
    if (InitialStatus.State == ERealtimeStreamState::Error)
    {
        OutError = InitialStatus.LastError;
        Stream->Stop();
        if (Streams.Num() == 0)
        {
            Runtime->Shutdown();
        }
        return false;
    }
    Streams.Add(StreamKey, Stream);
    return true;
}

bool FRealtimeStreamManager::DestroyStream(const FString& StreamURL)
{
    FRealtimeStreamURLParts URLParts;
    FString Error;
    return ParseRealtimeStreamURL(StreamURL, URLParts, Error)
        && DestroyStreamByKey(URLParts.GetKey());
}

bool FRealtimeStreamManager::DestroyStreamByKey(const FString& StreamKey)
{
    TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe> Stream;
    if (!Streams.RemoveAndCopyValue(StreamKey, Stream))
    {
        return false;
    }
    Stream->Stop();
    if (Streams.Num() == 0)
    {
        Runtime->Shutdown();
    }
    return true;
}

void FRealtimeStreamManager::DestroyAllStreams()
{
    TArray<TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>> Pending;
    Streams.GenerateValueArray(Pending);
    Streams.Empty();
    for (TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>& Stream : Pending)
    {
        if (Stream)
        {
            Stream->Stop();
        }
    }
    if (Runtime)
    {
        Runtime->Shutdown();
    }
}

bool FRealtimeStreamManager::RequestIDR(const FString& StreamURL)
{
    FRealtimeStreamURLParts URLParts;
    FString Error;
    if (!ParseRealtimeStreamURL(StreamURL, URLParts, Error))
    {
        return false;
    }
    TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>* Stream = Streams.Find(URLParts.GetKey());
    if (!Stream)
    {
        return false;
    }
    (*Stream)->RequestIDR();
    return true;
}

bool FRealtimeStreamManager::GetStreamStatus(const FString& StreamURL, FRealtimeStreamStatus& OutStatus) const
{
    FRealtimeStreamURLParts URLParts;
    FString Error;
    if (!ParseRealtimeStreamURL(StreamURL, URLParts, Error))
    {
        return false;
    }
    const TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>* Stream = Streams.Find(URLParts.GetKey());
    if (!Stream)
    {
        return false;
    }
    OutStatus = (*Stream)->GetStatus();
    return true;
}

bool FRealtimeStreamManager::Tick(float DeltaSeconds)
{
    const double Now = FPlatformTime::Seconds();
    TArray<FString> StreamsToRemove;
    for (TPair<FString, TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>>& Pair : Streams)
    {
        if (Pair.Value && !Pair.Value->Tick(Now))
        {
            const FRealtimeStreamStatus Status = Pair.Value->GetStatus();
            if (Status.LastError == TEXT("The RenderTarget2D was destroyed."))
            {
                StreamsToRemove.Add(Pair.Key);
            }
        }
    }
    for (const FString& Name : StreamsToRemove)
    {
        DestroyStreamByKey(Name);
    }
    return true;
}
