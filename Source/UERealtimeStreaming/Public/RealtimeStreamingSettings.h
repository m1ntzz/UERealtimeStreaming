#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "RealtimeStreamingSettings.generated.h"

UCLASS(Config=UERealtimeStreaming, DefaultConfig, meta=(DisplayName="Realtime RTSP Streaming"))
class UEREALTIMESTREAMING_API URealtimeStreamingSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

    UPROPERTY(Config, EditAnywhere, Category="Server", meta=(ClampMin="1", ClampMax="32"))
    int32 NetworkThreadCount = 2;

    UPROPERTY(Config, EditAnywhere, Category="Logging")
    bool bWriteZLMLog = false;

    UPROPERTY(Config, EditAnywhere, Category="Server", meta=(FilePathFilter="ini"))
    FFilePath ZLMIniPath;
};
