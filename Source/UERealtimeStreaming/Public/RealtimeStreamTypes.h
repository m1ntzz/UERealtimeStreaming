#pragma once

#include "CoreMinimal.h"
#include "RealtimeStreamTypes.generated.h"

UENUM(BlueprintType)
enum class ERealtimeStreamState : uint8
{
    Stopped,
    Starting,
    Streaming,
    Stopping,
    Error
};

USTRUCT(BlueprintType)
struct UEREALTIMESTREAMING_API FRealtimeStreamConfig
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming")
    FString StreamURL = TEXT("rtsp://127.0.0.1:8554/live/camera01");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming", meta=(ClampMin="2", ClampMax="8192"))
    int32 Width = 1920;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming", meta=(ClampMin="2", ClampMax="8192"))
    int32 Height = 1080;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming", meta=(ClampMin="1", ClampMax="240"))
    int32 FPS = 30;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming", meta=(ClampMin="100000"))
    int32 Bitrate = 8000000;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Realtime Streaming", meta=(ClampMin="1"))
    int32 GOP = 30;

    bool Validate(FString& OutError) const;
};

USTRUCT(BlueprintType)
struct UEREALTIMESTREAMING_API FRealtimeStreamStatus
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    ERealtimeStreamState State = ERealtimeStreamState::Stopped;

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    FString StreamURL;

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    FString LastError;

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    int64 EncodedFrames = 0;

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    int64 DroppedFrames = 0;

    UPROPERTY(BlueprintReadOnly, Category="Realtime Streaming")
    int32 ReaderCount = 0;
};

struct FRealtimeStreamURLParts
{
    FString Host;
    int32 Port = 0;
    FString AppName;
    FString StreamName;

    FString GetKey() const { return AppName + TEXT("/") + StreamName; }
};

UEREALTIMESTREAMING_API bool ParseRealtimeStreamURL(
    const FString& StreamURL,
    FRealtimeStreamURLParts& OutParts,
    FString& OutError);

struct FEncodedVideoFrame
{
    TArray<uint8> Data;
    uint64 TimestampMs = 0;
    bool bKeyFrame = false;
};
