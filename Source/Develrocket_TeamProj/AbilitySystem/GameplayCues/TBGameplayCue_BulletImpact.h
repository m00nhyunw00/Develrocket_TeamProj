#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_Impact.h"
#include "TBGameplayCue_BulletImpact.generated.h"

// 총격의 혈탄 및 강화 혈탄색 처리
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_BulletImpact : public UTBGameplayCue_Impact
{
    GENERATED_BODY()

protected:
    // 충돌 지점에서 재생할 혈탄 파티클
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Bullet")
    TObjectPtr<UNiagaraSystem> BulletImpactSystem = nullptr;

    // 강화 공격의 혈탄 파티클 색상
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Bullet")
    FLinearColor EnhancedBulletBloodColor = FLinearColor(0.27f, 0.01f, 0.4f, 1.0f);

    virtual bool SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const override;
};
