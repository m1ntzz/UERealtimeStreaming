#pragma once

#include "CoreMinimal.h"
#include "RealtimeStreamTypes.h"

struct ID3D11Device;
struct ID3D11Texture2D;

class FNVENCEncoder
{
public:
    FNVENCEncoder();
    ~FNVENCEncoder();

    bool Initialize(ID3D11Device* Device, ID3D11Texture2D* NV12Texture, const FRealtimeStreamConfig& Config, FString& OutError);
    bool Encode(uint64 TimestampMs, bool bForceIDR, FEncodedVideoFrame& OutFrame, FString& OutError);
    void Shutdown();
    static bool IsCompiledIn();

private:
    struct FImpl;
    TUniquePtr<FImpl> Impl;
};
