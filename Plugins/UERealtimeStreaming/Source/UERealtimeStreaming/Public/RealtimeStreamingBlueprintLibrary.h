#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RealtimeStreamTypes.h"
#include "RealtimeStreamingBlueprintLibrary.generated.h"

class UTextureRenderTarget2D;

UCLASS()
class UEREALTIMESTREAMING_API URealtimeStreamingBlueprintLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Realtime Streaming")
    static bool StartRenderTargetStream(UTextureRenderTarget2D* RenderTarget, const FRealtimeStreamConfig& Config, FString& Error);

    UFUNCTION(BlueprintCallable, Category="Realtime Streaming")
    static bool StopStream(const FString& StreamURL);

    UFUNCTION(BlueprintCallable, Category="Realtime Streaming")
    static void StopAllStreams();

    UFUNCTION(BlueprintCallable, Category="Realtime Streaming")
    static bool ForceIDR(const FString& StreamURL);

    UFUNCTION(BlueprintPure, Category="Realtime Streaming")
    static bool GetStreamStatus(const FString& StreamURL, FRealtimeStreamStatus& Status);
};
