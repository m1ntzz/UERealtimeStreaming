#pragma once

#include "CoreMinimal.h"
#include "RealtimeStreamTypes.h"

class FZLMediaSource;

class FZLMRuntime
{
public:
    FZLMRuntime();
    ~FZLMRuntime();

    bool Initialize(int32 Port, int32 ThreadCount, bool bWriteLog, const FString& IniPath, FString& OutError);
    void Shutdown();
    bool IsReady() const;
    int32 GetPort() const;
    TUniquePtr<FZLMediaSource> CreateMediaSource(
        const FRealtimeStreamConfig& Config,
        const FRealtimeStreamURLParts& URLParts,
        FString& OutError);

private:
    friend class FZLMediaSource;
    struct FImpl;
    TUniquePtr<FImpl> Impl;
};

class FZLMediaSource
{
public:
    ~FZLMediaSource();
    bool Push(const FEncodedVideoFrame& Frame, FString& OutError);
    int32 GetReaderCount() const;

private:
    friend class FZLMRuntime;
    FZLMediaSource(FZLMRuntime& InRuntime, void* InMedia);
    FZLMRuntime& Runtime;
    void* Media = nullptr;
};
