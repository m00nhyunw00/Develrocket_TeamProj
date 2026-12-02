#include "AbilitySystem/Abilities/TBGameplayAbility_Projectile.h"

#include "TBGameplayTags.h"
#include "Character/TBCharacterBase.h"
#include "Engine/HitResult.h"
#include "Projectiles/TBProjectile.h"

UTBGameplayAbility_Projectile::UTBGameplayAbility_Projectile()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerExecution;
    ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;

    // 발사 동작과 후딜 동안 후속 공격 제한
    ActivationOwnedTags.AddTag(TBGameplayTags::State_Combat);
}

bool UTBGameplayAbility_Projectile::GetProjectileAimPoint(FVector& OutAimPoint) const
{
    const ATBCharacterBase* Attacker = Cast<ATBCharacterBase>(GetAvatarActorFromActorInfo());

    if (!IsValid(Attacker) || !Attacker->GetWorld())
    {
        return false;
    }

    if (!FMath::IsFinite(ProjectileAimTraceDistance) || ProjectileAimTraceDistance <= 0.0f)
    {
        return false;
    }

    // 서버 캐릭터의 눈 위치와 조준 회전
    FVector EyeLocation;
    FRotator ViewRotation;
    Attacker->GetActorEyesViewPoint(EyeLocation, ViewRotation);

    if (EyeLocation.ContainsNaN() || ViewRotation.ContainsNaN())
    {
        return false;
    }

    // 조준선에 충돌이 없을 때 사용할 끝점
    const FVector TraceEnd = EyeLocation + ViewRotation.Vector() * ProjectileAimTraceDistance;

    // 실제 투사체와 동일한 Projectile 응답을 기준으로 조준 검사
    constexpr ECollisionChannel ProjectileChannel = ECC_GameTraceChannel4;

    FHitResult AimHit;
    const bool bBlockingHit = Attacker->LineTraceByChannel(AimHit, EyeLocation, TraceEnd, ProjectileChannel);

    // 첫 차단 지점 또는 조준 검사 거리의 끝점
    OutAimPoint = bBlockingHit ? FVector(AimHit.ImpactPoint) : TraceEnd;
    return !OutAimPoint.ContainsNaN();
}

bool UTBGameplayAbility_Projectile::GetProjectileLaunchTransform_Implementation(FTransform& OutTransform) const
{
    const ATBCharacterBase* Attacker = Cast<ATBCharacterBase>(GetAvatarActorFromActorInfo());
    FVector AimPoint;
    if (!IsValid(Attacker) || !FMath::IsFinite(ProjectileSpawnHeightOffset) || !GetProjectileAimPoint(AimPoint)) return false;

    FVector EyeLocation;
    FRotator ViewRotation;
    Attacker->GetActorEyesViewPoint(EyeLocation, ViewRotation);

    // 시선의 상하 각도와 관계없이 월드 Z축으로 발사 높이 조절
    const FVector SpawnLocation = EyeLocation + FVector::UpVector * ProjectileSpawnHeightOffset;

    // 실제 발사 위치에서 조준 지점을 향하는 방향
    FVector LaunchDirection = AimPoint - SpawnLocation;

    if (SpawnLocation.ContainsNaN() || LaunchDirection.ContainsNaN() || !LaunchDirection.Normalize())
    {
        return false;
    }

    OutTransform = FTransform(LaunchDirection.Rotation(), SpawnLocation);
    return OutTransform.IsValid();
}

void UTBGameplayAbility_Projectile::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    ATBCharacterBase* Attacker = ActorInfo ? Cast<ATBCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;

    if (!IsValid(Attacker) || !ProjectileClass || (bWaitForRecovery && !ThirdPersonMontage))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 피해량 확정, 비용·쿨다운 처리, 몽타주 재생
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

    if (!IsActive())
    {
        return;
    }

    if (!ShouldLaunchProjectileOnActivate())
    {
        return;
    }

    if (ActorInfo->IsNetAuthority() && !LaunchAttackProjectile())
    {
        if (IsActive()) EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 후딜 대기 여부에 따른 발사 동작 종료
    if (IsActive() && !bWaitForRecovery)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
    }
}

bool UTBGameplayAbility_Projectile::LaunchAttackProjectile()
{
    ATBCharacterBase* Attacker = Cast<ATBCharacterBase>(GetAvatarActorFromActorInfo());
    if (!IsActive() || !CurrentActorInfo || !CurrentActorInfo->IsNetAuthority() || !IsValid(Attacker) || !ProjectileClass)
    {
        return false;
    }

    FTransform SpawnTransform;
    if (!GetProjectileLaunchTransform(SpawnTransform) || !IsActive()) return false;

    ATBProjectile* Projectile = Attacker->SpawnAttackProjectile(ProjectileClass, SpawnTransform);
    if (!IsValid(Projectile)) return false;
    if (!IsActive())
    {
        Projectile->Destroy();
        return false;
    }

    ActiveProjectile = Projectile;

    // 충돌 활성화 전에 피해량·크기·부가 효과 확정
    if (!ConfigureProjectileBeforeLaunch(Projectile) || !IsActive()
        || !Projectile->InitializeAttackDamage(Attacker, GetProjectileDamageAtLaunch(), AllowedTargetClasses, RequiresUnblockedAttackerOnHit(), bUseSlashImpact, HeadshotSettings))
    {
        return false;
    }

    const bool bLaunchSucceeded = Projectile->Launch();
    if (bLaunchSucceeded)
    {
        // 즉시 충돌이나 외부 종료가 발생해도 발사 성공과 독립 수명 유지
        ActiveProjectile.Reset();
        MarkAttackActionCompleted();
    }
    return bLaunchSucceeded;
}

void UTBGameplayAbility_Projectile::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsActive())
    {
        return;
    }

    ATBProjectile* Projectile = ActiveProjectile.Get();
    ActiveProjectile.Reset();

    // 발사 준비 중 실패한 서버 투사체 정리
    if (IsValid(Projectile) && Projectile->HasAuthority() && !Projectile->HasLaunched() && !Projectile->IsActorBeingDestroyed())
    {
        Projectile->Destroy();
    }

    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
