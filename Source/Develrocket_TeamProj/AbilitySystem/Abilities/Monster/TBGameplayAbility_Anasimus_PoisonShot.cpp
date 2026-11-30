#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_Anasimus_PoisonShot.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimMontage.h"
#include "Animation/Monster/TBAnimNotify_AnasimusPoisonFire.h"
#include "Character/Human/TBCitizen.h"
#include "Character/Monster/TBMonster.h"
#include "Character/Player/TBPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Projectiles/TBProjectile.h"
#include "TBGameplayTags.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
bool IsPoisonShotTarget(const AActor* Target)
{
    if (!IsValid(Target) || !(Target->IsA<ATBPlayer>() || Target->IsA<ATBMonster>() || Target->IsA<ATBCitizen>()))
    {
        return false;
    }
    const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    return IsValid(ASC) && ASC->GetAvatarActor() == Target && !ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead);
}
}

UTBGameplayAbility_Anasimus_PoisonShot::UTBGameplayAbility_Anasimus_PoisonShot()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat));
    ActivationOwnedTags.AddTag(TBGameplayTags::State_Combat);
    ActivationOwnedTags.AddTag(TBGameplayTags::State_MovementBlocked);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Combat);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_MovementBlocked);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Draining);

    static const ConstructorHelpers::FClassFinder<UGameplayEffect> CooldownEffect(
        TEXT("/Game/_Game/Blueprints/AbilitySystem/Monster/GE_Monster_SkillCooldown"));
    SkillCooldownEffectClass = CooldownEffect.Class;
    SkillCooldownDuration = 5.f;
}

bool UTBGameplayAbility_Anasimus_PoisonShot::CanUseAgainst(const ATBMonster* Monster, const AActor* Target) const
{
    if (!IsValid(Monster) || !Monster->HasAuthority() || Monster->IsDead()
        || Monster->GetMonsterBehavior() != ETBMonsterBehavior::Anasimus || Monster == Target
        || !IsPoisonShotTarget(Target) || Monster->GetWorld() != Target->GetWorld()
        || !Monster->GetMesh() || !Monster->GetMesh()->GetAnimInstance()
        || !ProjectileClass || !ThirdPersonMontage || !FMath::IsFinite(ShotDamage) || ShotDamage <= 0.f)
    {
        return false;
    }

    const AAIController* Controller = Cast<AAIController>(Monster->GetController());
    return Controller && Controller->LineOfSightTo(Target)
        && ThirdPersonMontage->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event)
        {
            return Cast<UTBAnimNotify_AnasimusPoisonFire>(Event.Notify.Get()) && Event.bTriggerOnDedicatedServer;
        });
}

void UTBGameplayAbility_Anasimus_PoisonShot::ActivateAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    const ATBMonster* Monster = ActorInfo ? Cast<ATBMonster>(ActorInfo->AvatarActor.Get()) : nullptr;
    AActor* Target = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
    if (!CanUseAgainst(Monster, Target))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }
    ShotTarget = Target;
    bFireNotifyConsumed = false;
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UTBGameplayAbility_Anasimus_PoisonShot::OnActionCommitted()
{
    Super::OnActionCommitted();
    ATBMonster* Monster = Cast<ATBMonster>(GetAvatarActorFromActorInfo());
    AAIController* Controller = IsValid(Monster) ? Cast<AAIController>(Monster->GetController()) : nullptr;
    if (!Controller || !Monster->GetMesh())
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }
    Controller->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();
    if (const AActor* Target = ShotTarget.Get())
    {
        const FRotator Facing(0.f, (Target->GetActorLocation() - Monster->GetActorLocation()).Rotation().Yaw, 0.f);
        Controller->SetControlRotation(Facing);
        Monster->SetActorRotation(Facing);
    }
    USkeletalMeshComponent* Mesh = Monster->GetMesh();
    ShotMesh = Mesh;
    PreviousVisibilityTickOption = static_cast<uint8>(Mesh->VisibilityBasedAnimTickOption);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void UTBGameplayAbility_Anasimus_PoisonShot::FireFromNotify(const UAnimSequenceBase* Animation)
{
    ATBMonster* Monster = Cast<ATBMonster>(GetAvatarActorFromActorInfo());
    const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!IsActive() || bFireNotifyConsumed || !Animation || Animation != ThirdPersonMontage.Get()
        || !IsValid(Monster) || !Monster->HasAuthority() || Monster->IsDead() || !ASC
        || ASC->GetAnimatingAbility() != this || ASC->GetCurrentMontage() != Animation
        || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned))
    {
        return;
    }
    bFireNotifyConsumed = true;
    const AActor* Target = ShotTarget.Get();
    if (!IsPoisonShotTarget(Target))
    {
        return;
    }

    const float CapsuleRadius = Monster->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FVector BodyOrigin = Monster->GetActorLocation() + FVector(0, 0, 35);
    const USkeletalMeshComponent* Mesh = ShotMesh.Get();
    const FVector Muzzle = Mesh && !MuzzleSocket.IsNone() && Mesh->DoesSocketExist(MuzzleSocket)
        ? Mesh->GetSocketLocation(MuzzleSocket) : BodyOrigin + Monster->GetActorForwardVector() * (CapsuleRadius + 20.f);
    const FVector Direction = (Target->GetActorLocation() - Muzzle).GetSafeNormal();
    FCollisionQueryParams MuzzleTrace(SCENE_QUERY_STAT(AnasimusPoisonMuzzle), false, Monster);
    MuzzleTrace.AddIgnoredActor(Target);
    if (Direction.IsNearlyZero() || Monster->GetWorld()->LineTraceTestByChannel(BodyOrigin, Muzzle, ECC_GameTraceChannel4, MuzzleTrace))
    {
        return;
    }
    ATBProjectile* Projectile = Monster->SpawnAttackProjectile(ProjectileClass, FTransform(Direction.Rotation(), Muzzle));
    if (IsValid(Projectile) && (!Projectile->InitializeAttackDamage(Monster, ShotDamage,
        { ATBPlayer::StaticClass(), ATBMonster::StaticClass(), ATBCitizen::StaticClass() }, false) || !Projectile->Launch()))
    {
        Projectile->Destroy();
    }
}

void UTBGameplayAbility_Anasimus_PoisonShot::EndAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility, bool bWasCancelled)
{
    if (USkeletalMeshComponent* Mesh = ShotMesh.Get())
    {
        Mesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(PreviousVisibilityTickOption);
    }
    ShotMesh.Reset();
    ShotTarget.Reset();
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
