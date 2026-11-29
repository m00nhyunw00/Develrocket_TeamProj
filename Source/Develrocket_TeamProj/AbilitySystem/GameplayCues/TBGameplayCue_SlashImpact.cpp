#include "TBGameplayCue_SlashImpact.h"

#include "AbilitySystem/GameplayCues/TBImpactEffectContext.h"
#include "Math/RotationMatrix.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

FVector UTBGameplayCue_SlashImpact::ResolveSlashDirection(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    FVector SlashDirection = FVector::ZeroVector;
    const FGameplayEffectContext* Context = Parameters.EffectContext.Get();
    if (Context && Context->GetScriptStruct()->IsChildOf(FTBImpactEffectContext::StaticStruct()))
    {
        SlashDirection = static_cast<const FTBImpactEffectContext*>(Context)->SlashDirection;
    }

    if (!SlashDirection.ContainsNaN())
    {
        SlashDirection = FVector::VectorPlaneProject(SlashDirection, ImpactNormal).GetSafeNormal();
        if (!SlashDirection.IsNearlyZero())
        {
            return SlashDirection;
        }
    }

    // 첫 명중이나 표면을 정면으로 관통하는 경우의 안정적인 접선
    FVector Tangent;
    FVector Bitangent;
    ImpactNormal.FindBestAxisVectors(Tangent, Bitangent);
    return Tangent;
}

bool UTBGameplayCue_SlashImpact::SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const
{
    return SpawnParticle(MyTarget, SlashImpactSystem.Get(), SpawnLocation, ImpactNormal, TargetBloodColor, Parameters);
}

FRotator UTBGameplayCue_SlashImpact::GetParticleRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    // 로컬 X는 표면 바깥쪽, 로컬 Y는 베기 방향
    const FQuat SurfaceRotation = FRotationMatrix::MakeFromXY(ImpactNormal, ResolveSlashDirection(Parameters, ImpactNormal)).ToQuat();
    return (SurfaceRotation * SlashParticleRotationOffset.Quaternion()).Rotator();
}

FRotator UTBGameplayCue_SlashImpact::GetDecalRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    // 로컬 X는 투영 깊이, 긴 로컬 Y축은 상처가 뻗는 방향
    return FRotationMatrix::MakeFromXY(-ImpactNormal, ResolveSlashDirection(Parameters, ImpactNormal)).Rotator();
}

void UTBGameplayCue_SlashImpact::ConfigureParticle(UNiagaraComponent& Particle, const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    Particle.SetVariableVec3(TEXT("User.SlashDirection"), ResolveSlashDirection(Parameters, ImpactNormal));
}
