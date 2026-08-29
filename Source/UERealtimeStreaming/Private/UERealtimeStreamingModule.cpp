#include "UERealtimeStreamingModule.h"
#include "RealtimeStreamManager.h"
#include "Containers/Ticker.h"

DEFINE_LOG_CATEGORY_STATIC(LogUERealtimeStreaming, Log, All);

void FUERealtimeStreamingModule::StartupModule()
{
    StreamManager = MakeUnique<FRealtimeStreamManager>();
    TickerHandle = FTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateRaw(StreamManager.Get(), &FRealtimeStreamManager::Tick));

#if !WITH_NVIDIA_NVENC
    UE_LOG(LogUERealtimeStreaming, Warning, TEXT("NVENC headers were not found; streaming will remain unavailable until ThirdParty/NVENC is installed and the plugin is rebuilt."));
#endif
#if !WITH_ZLMEDIAKIT
    UE_LOG(LogUERealtimeStreaming, Warning, TEXT("mk_api.dll was not found; install ZLMediaKit under ThirdParty/ZLMediaKit and rebuild."));
#endif
}

void FUERealtimeStreamingModule::ShutdownModule()
{
    if (TickerHandle.IsValid())
    {
        FTicker::GetCoreTicker().RemoveTicker(TickerHandle);
        TickerHandle.Reset();
    }
    if (StreamManager)
    {
        StreamManager->DestroyAllStreams();
        StreamManager.Reset();
    }
}

FUERealtimeStreamingModule& FUERealtimeStreamingModule::Get()
{
    return FModuleManager::LoadModuleChecked<FUERealtimeStreamingModule>(TEXT("UERealtimeStreaming"));
}

bool FUERealtimeStreamingModule::IsAvailable()
{
    return FModuleManager::Get().IsModuleLoaded(TEXT("UERealtimeStreaming"));
}

FRealtimeStreamManager& FUERealtimeStreamingModule::GetStreamManager() const
{
    check(StreamManager);
    return *StreamManager;
}

IMPLEMENT_MODULE(FUERealtimeStreamingModule, UERealtimeStreaming)
