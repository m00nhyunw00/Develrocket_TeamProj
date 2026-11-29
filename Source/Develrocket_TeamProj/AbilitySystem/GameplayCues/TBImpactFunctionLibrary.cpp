#include "AbilitySystem/GameplayCues/TBImpactFunctionLibrary.h"

#include "AbilitySystem/GameplayCues/TBImpactEffectContext.h"
#include "AbilitySystemComponent.h"
#include "Character/TBCharacterBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"

namespace
{
    // 캡슐·초기 겹침 판정을 시각용 물리 에셋 표면과 본 정보로 보완
    FHitResult ResolveSlashSurface(ATBCharacterBase* Attacker, const FHitResult& Hit)
    {
        ATBCharacterBase* Target = Cast<ATBCharacterBase>(Hit.GetActor());
        USkeletalMeshComponent* Mesh = Target ? Target->GetMesh() : nullptr;
        if (!IsValid(Mesh)) return Hit;

        if (Hit.GetComponent() == Mesh && !Hit.BoneName.IsNone()
            && Mesh->GetBoneIndex(Hit.BoneName) != INDEX_NONE && !Hit.ImpactNormal.IsNearlyZero()) return Hit;

        const FVector Point = Hit.ImpactPoint.IsNearlyZero() ? Mesh->Bounds.Origin : FVector(Hit.ImpactPoint);
        const FVector Incoming = (Point - Attacker->GetActorLocation()).GetSafeNormal(UE_SMALL_NUMBER, Attacker->GetActorForwardVector());
        const float Reach = FMath::Max(100.0, Mesh->Bounds.SphereRadius * 2.0);
        FHitResult SurfaceHit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(SlashImpactSurface), false);
        if (Mesh->LineTraceComponent(SurfaceHit, Point - Incoming * Reach, Point + Incoming * Reach, Query))
        {
            return SurfaceHit;
        }

        FVector Position, Normal;
        FName Bone;
        float Distance = 0.0f;
        if (Mesh->K2_GetClosestPointOnPhysicsAsset(Point - Incoming * Reach, Position, Normal, Bone, Distance))
        {
            FHitResult Result(Target, Mesh, Position, Normal);
            Result.BoneName = Bone;
            Result.bBlockingHit = true;
            Result.TraceStart = Hit.TraceStart;
            Result.TraceEnd = Hit.TraceEnd;
            return Result;
        }

        // 표면을 찾지 못하면 본 부착 데칼은 생략하고 접촉 위치의 파티클만 허용
        FHitResult Result = Hit;
        if (Result.ImpactNormal.IsNearlyZero()) Result.ImpactNormal = -Incoming;
        return Result;
    }
}

void TBImpact::ExecuteSlash(ATBCharacterBase* Attacker, const FHitResult& HitResult, const FVector& SlashDirection)
{
    if (!IsValid(Attacker) || !Attacker->HasAuthority() || !IsValid(HitResult.GetActor())) return;
    UAbilitySystemComponent* ASC = Attacker->GetAbilitySystemComponent();
    const ATBCharacterBase* Target = Cast<ATBCharacterBase>(HitResult.GetActor());
    if (!IsValid(ASC) || !Target) return;

    const FGameplayTag CueTag = Target->GetImpactCueTag(ETBImpactType::Slash);
    if (!CueTag.IsValid()) return;

    const FHitResult SurfaceHit = ResolveSlashSurface(Attacker, HitResult);
    FTBImpactEffectContext* Context = new FTBImpactEffectContext();
    Context->AddInstigator(Attacker, Attacker);
    Context->AddHitResult(SurfaceHit, true);
    Context->SlashDirection = SlashDirection.ContainsNaN() ? FVector::ZeroVector : SlashDirection.GetSafeNormal();
    FGameplayCueParameters Parameters{FGameplayEffectContextHandle(Context)};
    Parameters.Location = SurfaceHit.ImpactPoint;
    Parameters.Normal = SurfaceHit.ImpactNormal;
    Parameters.Instigator = Attacker;
    Parameters.EffectCauser = Attacker;

    FScopedPredictionWindow PredictionWindow(ASC, FPredictionKey(), false);
    ASC->ExecuteGameplayCue(CueTag, Parameters);
}
