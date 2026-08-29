#include "RealtimeStreamingBlueprintLibrary.h"
#include "RealtimeStreamManager.h"
#include "UERealtimeStreamingModule.h"

bool URealtimeStreamingBlueprintLibrary::StartRenderTargetStream(UTextureRenderTarget2D* RenderTarget, const FRealtimeStreamConfig& Config, FString& Error)
{
    return FUERealtimeStreamingModule::Get().GetStreamManager().CreateStream(RenderTarget, Config, Error);
}

bool URealtimeStreamingBlueprintLibrary::StopStream(const FString& StreamURL)
{
    return FUERealtimeStreamingModule::Get().GetStreamManager().DestroyStream(StreamURL);
}

void URealtimeStreamingBlueprintLibrary::StopAllStreams()
{
    FUERealtimeStreamingModule::Get().GetStreamManager().DestroyAllStreams();
}

bool URealtimeStreamingBlueprintLibrary::ForceIDR(const FString& StreamURL)
{
    return FUERealtimeStreamingModule::Get().GetStreamManager().RequestIDR(StreamURL);
}

bool URealtimeStreamingBlueprintLibrary::GetStreamStatus(const FString& StreamURL, FRealtimeStreamStatus& Status)
{
    return FUERealtimeStreamingModule::Get().GetStreamManager().GetStreamStatus(StreamURL, Status);
}
