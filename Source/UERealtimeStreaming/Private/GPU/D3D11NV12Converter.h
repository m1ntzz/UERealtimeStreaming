#pragma once

#include "CoreMinimal.h"

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct ID3D11VideoDevice;
struct ID3D11VideoContext;
struct ID3D11VideoProcessorEnumerator;
struct ID3D11VideoProcessor;
struct ID3D11VideoProcessorInputView;

class FD3D11NV12Converter
{
public:
    FD3D11NV12Converter();
    ~FD3D11NV12Converter();

    bool Initialize(ID3D11Device* InDevice, int32 SourceWidth, int32 SourceHeight, int32 OutputWidth, int32 OutputHeight, FString& OutError);
    bool Convert(ID3D11Texture2D* SourceTexture, FString& OutError);
    ID3D11Texture2D* GetOutputTexture() const { return OutputTexture; }
    bool MatchesInputSize(int32 InWidth, int32 InHeight) const { return InputWidth == InWidth && InputHeight == InHeight; }
    void Shutdown();

private:
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* DeviceContext = nullptr;
    ID3D11VideoDevice* VideoDevice = nullptr;
    ID3D11VideoContext* VideoContext = nullptr;
    ID3D11VideoProcessorEnumerator* Enumerator = nullptr;
    ID3D11VideoProcessor* Processor = nullptr;
    ID3D11Texture2D* InputTexture = nullptr;
    ID3D11VideoProcessorInputView* InputView = nullptr;
    ID3D11Texture2D* OutputTexture = nullptr;
    uint32 InputTextureFormat = 0;
    int32 Width = 0;
    int32 Height = 0;
    int32 InputWidth = 0;
    int32 InputHeight = 0;
};
