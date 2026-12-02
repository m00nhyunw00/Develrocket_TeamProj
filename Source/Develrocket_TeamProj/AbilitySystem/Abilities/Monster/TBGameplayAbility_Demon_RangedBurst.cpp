#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_Demon_RangedBurst.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Human/TBCitizen.h"
#include "Character/Monster/TBMonster.h"
#include "Character/Player/TBPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "NiagaraSystem.h"
#include "Projectiles/TBDemonBurstProjectile.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

UTBGameplayAbility_Demon_RangedBurst::UTBGameplayAbility_Demon_RangedBurst()
{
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
	SkillCooldownDuration = 6.f;
	static const ConstructorHelpers::FObjectFinder<UNiagaraSystem> DefaultEffect(
		TEXT("/Game/_Assets/_Original/Cursed_Magic/VFX_Niagara/NS_Cursed_Magic_Projectile1_Base.NS_Cursed_Magic_Projectile1_Base"));
	ProjectileEffect = DefaultEffect.Object;
}

const FGameplayTagContainer& UTBGameplayAbility_Demon_RangedBurst::GetConfiguredSkillCooldownTags() const
{
	static const FGameplayTagContainer Tags(TBGameplayTags::Cooldown_DemonRangedBurst);
	return Tags;
}

bool UTBGameplayAbility_Demon_RangedBurst::CanUseAgainst(const ATBMonster* Monster, const AActor* Target) const
{
	if (!IsValid(Monster) || !Monster->HasAuthority() || Monster->IsActionBlocked()
		|| Monster->GetMonsterBehavior() != ETBMonsterBehavior::Demon || !IsValid(Target)
		|| Target == Monster || Monster->GetWorld() != Target->GetWorld()
		|| !(Target->IsA<ATBPlayer>() || Target->IsA<ATBMonster>() || Target->IsA<ATBCitizen>())
		|| !FMath::IsFinite(ShotDamage) || ShotDamage <= 0.f || !FMath::IsFinite(ProjectileSpeed) || ProjectileSpeed <= 0.f
		|| !FMath::IsFinite(FirstShotDelay) || FirstShotDelay < 0.f
		|| !FMath::IsFinite(ShotInterval) || ShotInterval < 0.05f || ShotsPerBurst < 1 || ShotsPerBurst > 16)
	{
		return false;
	}
	const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	const AAIController* Controller = Cast<AAIController>(Monster->GetController());
	return IsValid(TargetASC) && TargetASC->GetAvatarActor() == Target
		&& !TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead) && Controller && Controller->LineOfSightTo(Target);
}

void UTBGameplayAbility_Demon_RangedBurst::ActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATBMonster* Monster = ActorInfo ? Cast<ATBMonster>(ActorInfo->AvatarActor.Get()) : nullptr;
	AActor* Target = TriggerEventData ? const_cast<AActor*>(TriggerEventData->Target.Get()) : nullptr;
	if (!CanUseAgainst(Monster, Target))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ShotTarget = Target;
	ShotsRemaining = ShotsPerBurst;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive()) return;

	if (AAIController* Controller = Cast<AAIController>(Monster->GetController()))
	{
		Controller->StopMovement();
	}
	Monster->GetCharacterMovement()->StopMovementImmediately();
	if (FirstShotDelay > 0.f)
	{
		Monster->GetWorldTimerManager().SetTimer(ShotTimer, this, &ThisClass::FireNextShot, FirstShotDelay, false);
	}
	else
	{
		FireNextShot();
	}
}

void UTBGameplayAbility_Demon_RangedBurst::FireNextShot()
{
	ATBMonster* Monster = Cast<ATBMonster>(GetAvatarActorFromActorInfo());
	AActor* Target = ShotTarget.Get();
	if (!CanUseAgainst(Monster, Target))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	const FVector Origin = Monster->GetActorLocation() + FVector(0.0, 0.0, 25.0);
	const FRotator Facing(0.0, (Target->GetActorLocation() - Origin).Rotation().Yaw, 0.0);
	Monster->SetActorRotation(Facing);
	if (AAIController* Controller = Cast<AAIController>(Monster->GetController())) Controller->SetControlRotation(Facing);
	const USkeletalMeshComponent* Mesh = Monster->GetMesh();
	const FVector Muzzle = Mesh && !MuzzleSocket.IsNone() && Mesh->DoesSocketExist(MuzzleSocket)
		? Mesh->GetSocketLocation(MuzzleSocket)
		: Origin + Facing.Vector() * (Monster->GetCapsuleComponent()->GetScaledCapsuleRadius() + 30.f);
	const FVector Direction = (Target->GetActorLocation() - Muzzle).GetSafeNormal();
	FCollisionQueryParams MuzzleQuery(SCENE_QUERY_STAT(DemonBurstMuzzle), false, Monster);
	MuzzleQuery.AddIgnoredActor(Target);
	UWorld* World = Monster->GetWorld();
	if (Direction.IsNearlyZero() || World->LineTraceTestByChannel(Origin, Muzzle, ECC_GameTraceChannel4, MuzzleQuery))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	auto* Projectile = Cast<ATBDemonBurstProjectile>(Monster->SpawnAttackProjectile(
		ATBDemonBurstProjectile::StaticClass(), FTransform(Direction.Rotation(), Muzzle)));
	if (!IsValid(Projectile) || !Projectile->ConfigureFlight(ProjectileSpeed, ProjectileEffect)
		|| !Projectile->InitializeAttackDamage(Monster, ShotDamage,
			{ATBPlayer::StaticClass(), ATBMonster::StaticClass(), ATBCitizen::StaticClass()}, false)
		|| !Projectile->Launch())
	{
		if (IsValid(Projectile)) Projectile->Destroy();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	if (--ShotsRemaining > 0)
	{
		World->GetTimerManager().SetTimer(ShotTimer, this, &ThisClass::FireNextShot, ShotInterval, false);
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UTBGameplayAbility_Demon_RangedBurst::EndAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(ShotTimer);
	ShotTarget.Reset();
	ShotsRemaining = 0;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
