#include "AbilitySystem/GameplayCues/TBImpactEffectContext.h"

FTBImpactEffectContext* FTBImpactEffectContext::Duplicate() const
{
    FTBImpactEffectContext* Copy = new FTBImpactEffectContext();
    *Copy = *this;
    if (GetHitResult())
    {
        Copy->AddHitResult(*GetHitResult(), true);
    }
    return Copy;
}

bool FTBImpactEffectContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
    bool bBaseSuccess = false;
    const bool bMapped = FGameplayEffectContext::NetSerialize(Ar, Map, bBaseSuccess);
    bool bDirectionSuccess = false;
    SlashDirection.NetSerialize(Ar, Map, bDirectionSuccess);
    bOutSuccess = bBaseSuccess && bDirectionSuccess && !Ar.IsError();
    return bMapped;
}
