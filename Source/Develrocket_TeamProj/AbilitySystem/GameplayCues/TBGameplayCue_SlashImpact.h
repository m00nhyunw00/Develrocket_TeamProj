#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_Impact.h"
#include "TBGameplayCue_SlashImpact.generated.h"

// 실제 베기 방향으로 검격 파티클과 상처 데칼을 정렬하는 Cue
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_SlashImpact : public UTBGameplayCue_Impact
{
    GENERATED_BODY()

protected:
    // 검격의 표면 내 방향에 맞춰 재생할 피격 파티클
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Slash")
    TObjectPtr<UNiagaraSystem> SlashImpactSystem = nullptr;

    // 파티클 에셋의 로컬 축 차이를 보정하는 회전
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Slash")
    FRotator SlashParticleRotationOffset = FRotator::ZeroRotator;

    virtual bool SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const override;
    virtual FRotator GetParticleRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const override;
    virtual FRotator GetDecalRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const override;
    virtual void ConfigureParticle(UNiagaraComponent& Particle, const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const override;

    // 서버에서 확정한 베기 방향을 피격 표면에 투영
    FVector ResolveSlashDirection(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const;
};
