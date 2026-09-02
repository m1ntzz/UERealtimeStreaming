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
#if WITH_EDITOR
    void HandleEndPIE(bool bIsSimulating);
#endif

    TUniquePtr<FRealtimeStreamManager> StreamManager;
    FDelegateHandle TickerHandle;
#if WITH_EDITOR
    FDelegateHandle EndPIEHandle;
#endif
};
