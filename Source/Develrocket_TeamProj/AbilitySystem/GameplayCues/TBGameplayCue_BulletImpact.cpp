#include "TBGameplayCue_BulletImpact.h"

#include "NiagaraSystem.h"

bool UTBGameplayCue_BulletImpact::SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const
{
    // 발사 시점의 강화 여부에 따른 혈탄 색상 선택
    const bool bEnhanced = Parameters.NormalizedMagnitude > 0.5f;
    const FLinearColor BulletBloodColor = bEnhanced ? EnhancedBulletBloodColor : FLinearColor(0.4f, 0.01f, 0.01f, 1.0f);
    return SpawnParticle(MyTarget, BulletImpactSystem.Get(), SpawnLocation, ImpactNormal, BulletBloodColor, Parameters);
}
