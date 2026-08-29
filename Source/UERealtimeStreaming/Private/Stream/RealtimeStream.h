#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "HAL/ThreadSafeBool.h"
#include "HAL/ThreadSafeCounter.h"
#include "RealtimeStreamTypes.h"

class UTextureRenderTarget2D;
class FTextureRenderTargetResource;
class FRunnableThread;
class FEvent;
class FD3D11NV12Converter;
class FNVENCEncoder;
class FZLMediaSource;

class FRealtimeStream : public TSharedFromThis<FRealtimeStream, ESPMode::ThreadSafe>
{
public:
    FRealtimeStream(UTextureRenderTarget2D* InRenderTarget, const FRealtimeStreamConfig& InConfig,
        TUniquePtr<FZLMediaSource>&& InMediaSource, const FString& InWorkerName);
    ~FRealtimeStream();

    bool Tick(double NowSeconds);
    void Stop();
    void RequestIDR();
    FRealtimeStreamStatus GetStatus() const;
    const FString& GetName() const { return WorkerName; }

    void ProcessOnRenderThread(FTextureRenderTargetResource* RenderTargetResource, uint64 TimestampMs);

private:
    class FMediaWorker : public FRunnable
    {
    public:
        FMediaWorker(FRealtimeStream& InOwner, TUniquePtr<FZLMediaSource>&& InSource);
        ~FMediaWorker();
        bool Start(FString& OutError);
        bool Enqueue(FEncodedVideoFrame&& Frame);
        int32 GetReaderCount() const;
        virtual uint32 Run() override;
        virtual void Stop() override;
        void Shutdown();

    private:
        FRealtimeStream& Owner;
        TUniquePtr<FZLMediaSource> Source;
        FCriticalSection PendingFrameMutex;
        TUniquePtr<FEncodedVideoFrame> PendingFrame;
        FThreadSafeBool bStopping = false;
        FRunnableThread* Thread = nullptr;
        FEvent* WakeEvent = nullptr;
        FThreadSafeCounter ReaderCount;
    };

    void SetState(ERealtimeStreamState NewState, const FString& Error = FString());
    void AddEncodedFrame();
    void AddDroppedFrame();

    TWeakObjectPtr<UTextureRenderTarget2D> RenderTarget;
    FRealtimeStreamConfig Config;
    FString WorkerName;
    double StartTimeSeconds = 0.0;
    double NextFrameSeconds = 0.0;

    mutable FCriticalSection StatusMutex;
    FRealtimeStreamStatus Status;
    FThreadSafeBool bStopping = false;
    FThreadSafeBool bForceIDR = true;
    FThreadSafeCounter FrameInFlight;

    TUniquePtr<FD3D11NV12Converter> Converter;
    TUniquePtr<FNVENCEncoder> Encoder;
    TUniquePtr<FMediaWorker> MediaWorker;
};
