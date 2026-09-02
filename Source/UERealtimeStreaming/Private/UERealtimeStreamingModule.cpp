#include "UERealtimeStreamingModule.h"
#include "RealtimeStreamManager.h"
#include "Containers/Ticker.h"

#if WITH_EDITOR
#include "Editor.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogUERealtimeStreaming, Log, All);

void FUERealtimeStreamingModule::StartupModule()
{
    StreamManager = MakeUnique<FRealtimeStreamManager>();
    TickerHandle = FTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateRaw(StreamManager.Get(), &FRealtimeStreamManager::Tick));

#if WITH_EDITOR
    EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FUERealtimeStreamingModule::HandleEndPIE);
#endif

#if !WITH_NVIDIA_NVENC
    UE_LOG(LogUERealtimeStreaming, Warning, TEXT("NVENC headers were not found; streaming will remain unavailable until ThirdParty/NVENC is installed and the plugin is rebuilt."));
#endif
#if !WITH_ZLMEDIAKIT
    UE_LOG(LogUERealtimeStreaming, Warning, TEXT("mk_api.dll was not found; install ZLMediaKit under ThirdParty/ZLMediaKit and rebuild."));
#endif
}

void FUERealtimeStreamingModule::ShutdownModule()
{
#if WITH_EDITOR
    if (EndPIEHandle.IsValid())
    {
        FEditorDelegates::EndPIE.Remove(EndPIEHandle);
        EndPIEHandle.Reset();
    }
#endif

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

#if WITH_EDITOR
void FUERealtimeStreamingModule::HandleEndPIE(bool bIsSimulating)
{
    (void)bIsSimulating;
    if (StreamManager)
    {
        UE_LOG(LogUERealtimeStreaming, Log, TEXT("PIE ended; stopping all realtime streams."));
        StreamManager->DestroyAllStreams();
    }
}
#endif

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
