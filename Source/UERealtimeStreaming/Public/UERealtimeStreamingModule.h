#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FRealtimeStreamManager;

class UEREALTIMESTREAMING_API FUERealtimeStreamingModule : public IModuleInterface
{
public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;

    static FUERealtimeStreamingModule& Get();
    static bool IsAvailable();
    FRealtimeStreamManager& GetStreamManager() const;

private:
    TUniquePtr<FRealtimeStreamManager> StreamManager;
    FDelegateHandle TickerHandle;
};
