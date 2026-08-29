#pragma once

#include "CoreMinimal.h"
#include "RealtimeStreamTypes.h"

class UTextureRenderTarget2D;
class FRealtimeStream;
class FZLMRuntime;

class UEREALTIMESTREAMING_API FRealtimeStreamManager
{
public:
    FRealtimeStreamManager();
    ~FRealtimeStreamManager();

    bool CreateStream(UTextureRenderTarget2D* RenderTarget, const FRealtimeStreamConfig& Config, FString& OutError);
    bool DestroyStream(const FString& StreamURL);
    void DestroyAllStreams();
    bool RequestIDR(const FString& StreamURL);
    bool GetStreamStatus(const FString& StreamURL, FRealtimeStreamStatus& OutStatus) const;
    bool Tick(float DeltaSeconds);

private:
    bool EnsureServer(int32 RequestedPort, FString& OutError);
    bool DestroyStreamByKey(const FString& StreamKey);

    TMap<FString, TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe>> Streams;
    TUniquePtr<FZLMRuntime> Runtime;
};
