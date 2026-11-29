#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "TBImpactEffectContext.generated.h"

// 피격 결과와 별개로 서버에서 확정한 검격 방향을 복제하는 Cue 전용 컨텍스트
USTRUCT()
struct DEVELROCKET_TEAMPROJ_API FTBImpactEffectContext : public FGameplayEffectContext
{
    GENERATED_BODY()

    UPROPERTY()
    FVector_NetQuantizeNormal SlashDirection = FVector::ZeroVector;

    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
    virtual FTBImpactEffectContext* Duplicate() const override;
    virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
};

template<>
struct TStructOpsTypeTraits<FTBImpactEffectContext> : TStructOpsTypeTraitsBase2<FTBImpactEffectContext>
{
    enum { WithNetSerializer = true, WithCopy = true };
};
