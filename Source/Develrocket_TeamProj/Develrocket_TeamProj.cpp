// Copyright Epic Games, Inc. All Rights Reserved.

#include "Develrocket_TeamProj.h"
#include "Modules/ModuleManager.h"
#include "UI/TBInputMode.h"

class FTBGameModule : public FDefaultGameModuleImpl
{
public:
    virtual void ShutdownModule() override
    {
        TBInputMode::Shutdown();
        FDefaultGameModuleImpl::ShutdownModule();
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FTBGameModule, Develrocket_TeamProj, "Develrocket_TeamProj");
