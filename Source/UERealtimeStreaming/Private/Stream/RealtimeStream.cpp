#include "Stream/RealtimeStream.h"
#include "Encoder/NVENCEncoder.h"
#include "GPU/D3D11NV12Converter.h"
#include "Media/ZLMAdapter.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TextureRenderTarget.h"
#include "Rendering/Texture2DResource.h"
#include "RHI.h"
#include "RenderingThread.h"
#include "HAL/PlatformProcess.h"
#include "HAL/RunnableThread.h"
#include "Misc/ScopeLock.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <d3d11.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

FRealtimeStream::FMediaWorker::FMediaWorker(FRealtimeStream& InOwner, TUniquePtr<FZLMediaSource>&& InSource)
    : Owner(InOwner), Source(MoveTemp(InSource))
{
    WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
}

FRealtimeStream::FMediaWorker::~FMediaWorker()
{
    Shutdown();
    if (WakeEvent)
    {
        FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
        WakeEvent = nullptr;
    }
}

bool FRealtimeStream::FMediaWorker::Start(FString& OutError)
{
    if (!Source || !WakeEvent)
    {
        OutError = TEXT("The MediaSource worker could not be initialized.");
        return false;
    }
    Thread = FRunnableThread::Create(this, *FString::Printf(TEXT("RTSPMedia_%s"), *Owner.GetName()), 0, TPri_AboveNormal);
    if (!Thread)
    {
        OutError = TEXT("Creating the MediaSource worker thread failed.");
        return false;
    }
    return true;
}

bool FRealtimeStream::FMediaWorker::Enqueue(FEncodedVideoFrame&& Frame)
{
    if (bStopping)
    {
        return false;
    }

    bool bReplacedStaleFrame = false;
    {
        FScopeLock Lock(&PendingFrameMutex);
        if (bStopping)
        {
            return false;
        }

        // Keep exactly one pending frame. If ZLMediaKit falls behind, replace the
        // stale frame instead of increasing glass-to-glass latency.
        bReplacedStaleFrame = PendingFrame.IsValid();
        PendingFrame = MakeUnique<FEncodedVideoFrame>(MoveTemp(Frame));
    }
    if (bReplacedStaleFrame)
    {
        Owner.AddDroppedFrame();
    }
    WakeEvent->Trigger();
    return true;
}

int32 FRealtimeStream::FMediaWorker::GetReaderCount() const
{
    return ReaderCount.GetValue();
}

uint32 FRealtimeStream::FMediaWorker::Run()
{
    while (!bStopping)
    {
        TUniquePtr<FEncodedVideoFrame> Frame;
        {
            FScopeLock Lock(&PendingFrameMutex);
            Frame = MoveTemp(PendingFrame);
        }
        if (Frame)
        {
            FString Error;
            if (!Source->Push(*Frame, Error))
            {
                Owner.SetState(ERealtimeStreamState::Error, Error);
                bStopping = true;
                continue;
            }
            ReaderCount.Set(Source->GetReaderCount());
        }
        else if (!bStopping)
        {
            WakeEvent->Wait(20);
        }
    }
    return 0;
}

void FRealtimeStream::FMediaWorker::Stop()
{
    bStopping = true;
    if (WakeEvent)
    {
        WakeEvent->Trigger();
    }
}

void FRealtimeStream::FMediaWorker::Shutdown()
{
    Stop();
    if (Thread)
    {
        Thread->WaitForCompletion();
        delete Thread;
        Thread = nullptr;
    }
    {
        FScopeLock Lock(&PendingFrameMutex);
        PendingFrame.Reset();
    }
    Source.Reset();
}

FRealtimeStream::FRealtimeStream(UTextureRenderTarget2D* InRenderTarget, const FRealtimeStreamConfig& InConfig,
    TUniquePtr<FZLMediaSource>&& InMediaSource, const FString& InWorkerName)
    : RenderTarget(InRenderTarget), Config(InConfig), WorkerName(InWorkerName)
{
    Status.StreamURL = Config.StreamURL;
    Status.State = ERealtimeStreamState::Starting;
    StartTimeSeconds = FPlatformTime::Seconds();
    NextFrameSeconds = StartTimeSeconds;
    Converter = MakeUnique<FD3D11NV12Converter>();
    Encoder = MakeUnique<FNVENCEncoder>();
    MediaWorker = MakeUnique<FMediaWorker>(*this, MoveTemp(InMediaSource));
    FString Error;
    if (!MediaWorker->Start(Error))
    {
        SetState(ERealtimeStreamState::Error, Error);
    }
}

FRealtimeStream::~FRealtimeStream()
{
    Stop();
}

bool FRealtimeStream::Tick(double NowSeconds)
{
    if (bStopping || GetStatus().State == ERealtimeStreamState::Error)
    {
        return false;
    }
    UTextureRenderTarget2D* Target = RenderTarget.Get();
    if (!Target)
    {
        SetState(ERealtimeStreamState::Error, TEXT("The RenderTarget2D was destroyed."));
        return false;
    }
    if (NowSeconds + KINDA_SMALL_NUMBER < NextFrameSeconds)
    {
        return true;
    }

    const double Interval = 1.0 / static_cast<double>(Config.FPS);
    NextFrameSeconds = FMath::Max(NextFrameSeconds + Interval, NowSeconds);
    if (FrameInFlight.GetValue() > 0)
    {
        AddDroppedFrame();
        return true;
    }

    FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
    if (!Resource)
    {
        AddDroppedFrame();
        return true;
    }
    const uint64 TimestampMs = static_cast<uint64>((NowSeconds - StartTimeSeconds) * 1000.0);
    FrameInFlight.Increment();
    TSharedRef<FRealtimeStream, ESPMode::ThreadSafe> Self = AsShared();
    ENQUEUE_RENDER_COMMAND(UERealtimeStreamingProcessFrame)(
        [Self, Resource, TimestampMs](FRHICommandListImmediate& RHICmdList)
        {
            Self->ProcessOnRenderThread(Resource, TimestampMs);
            Self->FrameInFlight.Decrement();
        });
    return true;
}

void FRealtimeStream::ProcessOnRenderThread(FTextureRenderTargetResource* RenderTargetResource, uint64 TimestampMs)
{
    check(IsInRenderingThread());
    if (bStopping || !RenderTargetResource)
    {
        return;
    }
#if !PLATFORM_WINDOWS
    SetState(ERealtimeStreamState::Error, TEXT("Only Win64 D3D11 is supported."));
#else
    if (!GDynamicRHI || !FString(GDynamicRHI->GetName()).Equals(TEXT("D3D11"), ESearchCase::IgnoreCase))
    {
        SetState(ERealtimeStreamState::Error, TEXT("This release requires the D3D11 RHI. Launch UE4 with -d3d11."));
        return;
    }
    FTexture2DRHIRef TextureRHI = RenderTargetResource->GetRenderTargetTexture();
    ID3D11Texture2D* SourceTexture = TextureRHI.IsValid()
        ? static_cast<ID3D11Texture2D*>(TextureRHI->GetNativeResource()) : nullptr;
    if (!SourceTexture)
    {
        SetState(ERealtimeStreamState::Error, TEXT("Unable to obtain the RenderTarget native D3D11 texture."));
        return;
    }

    D3D11_TEXTURE2D_DESC SourceDesc = {};
    SourceTexture->GetDesc(&SourceDesc);
    if (Converter->GetOutputTexture() && !Converter->MatchesInputSize(SourceDesc.Width, SourceDesc.Height))
    {
        Encoder->Shutdown();
        Converter->Shutdown();
        bForceIDR = true;
    }
    if (!Converter->GetOutputTexture())
    {
        ID3D11Device* Device = nullptr;
        SourceTexture->GetDevice(&Device);
        FString Error;
        const bool bConverterReady = Converter->Initialize(Device, SourceDesc.Width, SourceDesc.Height, Config.Width, Config.Height, Error);
        if (bConverterReady && !Encoder->Initialize(Device, Converter->GetOutputTexture(), Config, Error))
        {
            Converter->Shutdown();
        }
        if (Device)
        {
            Device->Release();
        }
        if (!bConverterReady || !Converter->GetOutputTexture())
        {
            SetState(ERealtimeStreamState::Error, Error);
            return;
        }
    }

    FString Error;
    if (!Converter->Convert(SourceTexture, Error))
    {
        SetState(ERealtimeStreamState::Error, Error);
        return;
    }
    FEncodedVideoFrame Encoded;
    const bool bRequestIDR = bForceIDR;
    bForceIDR = false;
    if (!Encoder->Encode(TimestampMs, bRequestIDR, Encoded, Error))
    {
        SetState(ERealtimeStreamState::Error, Error);
        return;
    }
    if (!MediaWorker->Enqueue(MoveTemp(Encoded)))
    {
        AddDroppedFrame();
        return;
    }
    AddEncodedFrame();
    SetState(ERealtimeStreamState::Streaming);
#endif
}

void FRealtimeStream::Stop()
{
    if (bStopping)
    {
        return;
    }
    bStopping = true;
    SetState(ERealtimeStreamState::Stopping);

    if (IsInGameThread())
    {
        TSharedPtr<FRealtimeStream, ESPMode::ThreadSafe> Self = AsShared();
        ENQUEUE_RENDER_COMMAND(UERealtimeStreamingReleaseResources)(
            [Self](FRHICommandListImmediate& RHICmdList)
            {
                Self->Encoder->Shutdown();
                Self->Converter->Shutdown();
            });
        FlushRenderingCommands();
    }
    else
    {
        Encoder->Shutdown();
        Converter->Shutdown();
    }
    if (MediaWorker)
    {
        MediaWorker->Shutdown();
    }
    SetState(ERealtimeStreamState::Stopped);
}

void FRealtimeStream::RequestIDR() { bForceIDR = true; }

FRealtimeStreamStatus FRealtimeStream::GetStatus() const
{
    FScopeLock Lock(&StatusMutex);
    FRealtimeStreamStatus Copy = Status;
    Copy.ReaderCount = MediaWorker ? MediaWorker->GetReaderCount() : 0;
    return Copy;
}

void FRealtimeStream::SetState(ERealtimeStreamState NewState, const FString& Error)
{
    FScopeLock Lock(&StatusMutex);
    Status.State = NewState;
    if (!Error.IsEmpty())
    {
        Status.LastError = Error;
    }
}

void FRealtimeStream::AddEncodedFrame()
{
    FScopeLock Lock(&StatusMutex);
    ++Status.EncodedFrames;
}

void FRealtimeStream::AddDroppedFrame()
{
    FScopeLock Lock(&StatusMutex);
    ++Status.DroppedFrames;
}
