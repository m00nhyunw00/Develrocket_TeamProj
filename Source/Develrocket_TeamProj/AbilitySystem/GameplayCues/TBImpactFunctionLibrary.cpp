#include "AbilitySystem/GameplayCues/TBImpactFunctionLibrary.h"

#include "AbilitySystem/GameplayCues/TBImpactEffectContext.h"
#include "AbilitySystemComponent.h"
#include "Character/TBCharacterBase.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Volume.h"
#include "TBGameplayTags.h"

namespace
{
    // 표면과 베기 방향을 전달하는 공통 순간 Cue, 배경은 컴포넌트 복제에 의존하지 않음
    void ExecuteSlashCue(ATBCharacterBase* Attacker, UAbilitySystemComponent* ASC, const FGameplayTag& CueTag, const FHitResult& SurfaceHit, const FVector& SlashDirection, bool bIncludeHitResult)
    {
        FTBImpactEffectContext* Context = new FTBImpactEffectContext();
        Context->AddInstigator(Attacker, Attacker);
        if (bIncludeHitResult)
        {
            Context->AddHitResult(SurfaceHit, true);
        }
        Context->SlashDirection = SlashDirection.ContainsNaN() ? FVector::ZeroVector : SlashDirection.GetSafeNormal();
        FGameplayCueParameters Parameters{FGameplayEffectContextHandle(Context)};
        Parameters.Location = SurfaceHit.ImpactPoint;
        Parameters.Normal = SurfaceHit.ImpactNormal;
        Parameters.Instigator = Attacker;
        Parameters.EffectCauser = Attacker;

        FScopedPredictionWindow PredictionWindow(ASC, FPredictionKey(), false);
        ASC->ExecuteGameplayCue(CueTag, Parameters);
    }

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

    // 환경의 단순 충돌면·시작 겹침을 실제 메시 표면으로 보완
    bool ResolveWorldSlashSurface(ATBCharacterBase* Attacker, const FHitResult& Hit, FHitResult& OutHit)
    {
        UPrimitiveComponent* Component = Hit.GetComponent();
        const FVector Point = Hit.ImpactPoint;
        if (!IsValid(Component) || Point.ContainsNaN()) return false;

        FVector Normal = Hit.ImpactNormal.GetSafeNormal();
        if (Normal.IsNearlyZero()) Normal = Hit.Normal.GetSafeNormal();
        if (Normal.IsNearlyZero()) Normal = (Attacker->GetActorLocation() - Point).GetSafeNormal();
        if (Normal.ContainsNaN() || Normal.IsNearlyZero()) return false;

        const float Reach = FMath::Max(32.0f, Hit.PenetrationDepth + 16.0f);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(WorldSlashImpactSurface), true);
        if (Component->LineTraceComponent(OutHit, Point + Normal * Reach, Point - Normal * Reach, Query)
            && !OutHit.ImpactPoint.ContainsNaN() && !OutHit.ImpactNormal.ContainsNaN() && !OutHit.ImpactNormal.IsNearlyZero())
        {
            return true;
        }

        // 시작 겹침의 내부 지점을 그대로 사용하면 공중이나 벽 내부에 자국이 생김
        if (Hit.bStartPenetrating || Hit.ImpactNormal.ContainsNaN() || Hit.ImpactNormal.IsNearlyZero()) return false;
        OutHit = Hit;
        OutHit.ImpactNormal = Hit.ImpactNormal.GetSafeNormal();
        return true;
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
    ExecuteSlashCue(Attacker, ASC, CueTag, SurfaceHit, SlashDirection, true);
}

void TBImpact::ExecuteWorldSlash(ATBCharacterBase* Attacker, const FHitResult& HitResult, const FVector& SlashDirection)
{
    AActor* Target = HitResult.GetActor();
    UPrimitiveComponent* Component = HitResult.GetComponent();
    if (!IsValid(Attacker) || !Attacker->HasAuthority() || Attacker->IsActionBlocked()
        || !IsValid(Target) || Target == Attacker || Target->IsA<APawn>() || Target->IsA<AVolume>()
        || !IsValid(Component) || !HitResult.bBlockingHit)
    {
        return;
    }

    const ECollisionChannel ObjectType = Component->GetCollisionObjectType();
    if (ObjectType != ECC_WorldStatic && ObjectType != ECC_WorldDynamic) return;

    UAbilitySystemComponent* ASC = Attacker->GetAbilitySystemComponent();
    if (!IsValid(ASC) || ASC->GetAvatarActor() != Attacker || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead)) return;

    FHitResult SurfaceHit;
    if (!ResolveWorldSlashSurface(Attacker, HitResult, SurfaceHit)) return;
    ExecuteSlashCue(Attacker, ASC, TBGameplayTags::GameplayCue_Impact_Slash_World, SurfaceHit, SlashDirection, false);
}
