#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Roll.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystemComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/TBStealthComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TBGameplayTags.h"

UTBGameplayAbility_Roll::UTBGameplayAbility_Roll()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	
	SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat_Mobility));

	// 구르기도 전투 액션으로 처리하여 ANS 밖의 일반 공격 발동 차단
	ActivationOwnedTags.AddTag(TBGameplayTags::State_Combat);
	ActivationOwnedTags.AddTag(TBGameplayTags::State_MovementBlocked);
	ActivationOwnedTags.AddTag(TBGameplayTags::State_Rolling);

	// 다른 전투 액션에서는 ANS를 통한 전환만 허용
	ActivationBlockedTags.AddTag(TBGameplayTags::State_Combat);
	ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
}

void UTBGameplayAbility_Roll::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// 시작이 확정된 새 구르기는 이전 은신을 해제하고 노티파이 시점 대기
	ATBPlayer* Player = Cast<ATBPlayer>(RollingCharacter.Get());
	if (IsActive() && Player && Player->HasAuthority())
	{
		if (UTBStealthComponent* Stealth = Player->GetStealthComponent())
		{
			Stealth->NotifyActionStarted(this);
		}
	}
}

void UTBGameplayAbility_Roll::StartRollStealth()
{
	ATBPlayer* Player = Cast<ATBPlayer>(RollingCharacter.Get());
	if (!IsActive() || bStartedRollStealth || !Player || !Player->HasAuthority()) return;
	if (UTBStealthComponent* Stealth = Player->GetStealthComponent())
	{
		Stealth->StartStealthForRoll(this);
		bStartedRollStealth = Stealth->IsStealthed();
	}
}

float UTBGameplayAbility_Roll::GetActionRootMotionTranslationScale() const
{
	return FMath::IsFinite(RollDistanceMultiplier) && RollDistanceMultiplier > 0.0f ? RollDistanceMultiplier : 1.0f;
}

void UTBGameplayAbility_Roll::OnActionCommitted()
{
	bStealthEligibleMovementCancel = false;
	bStartedRollStealth = false;
	Super::OnActionCommitted();

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;

	if (!Movement || Movement->MovementMode == MOVE_None
		|| !FMath::IsFinite(RollDistance) || RollDistance <= 0.0f
		|| !FMath::IsFinite(RollDuration) || RollDuration <= 0.0f)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	FVector Direction = Movement->GetCurrentAcceleration();
	Direction.Z = 0.0;

	// 방향키 입력이 없으면 정면으로 구르기
	if (Direction.IsNearlyZero())
	{
		Direction = Character->GetActorForwardVector();
		Direction.Z = 0.0;
	}

	Direction = Direction.GetSafeNormal();

	if (Direction.IsNearlyZero())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	RollingCharacter = Character;
	if (ATBPlayer* Player = Cast<ATBPlayer>(Character))
	{
		const float StartRotationDuration = FMath::IsFinite(RollStartRotationDuration) && RollStartRotationDuration > 0.0f ? RollStartRotationDuration : 0.1f;
		Player->BeginRollBodyRotation(Direction.Rotation().Yaw, FMath::Min(StartRotationDuration, RollDuration));
	}
	else
	{
		bSavedUseControllerRotationYaw = Character->bUseControllerRotationYaw;
		Character->bUseControllerRotationYaw = false;
		Character->SetActorRotation(FRotator(0.0, Direction.Rotation().Yaw, 0.0));
	}

	// 충돌 여부와 관계없이 같은 시간 동안 일정한 속도 적용
	const float RollSpeed = RollDistance * GetActionRootMotionTranslationScale() / RollDuration;

	UAbilityTask_ApplyRootMotionConstantForce* Task =
		UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
			this, TEXT("Roll"), Direction, RollSpeed, RollDuration,
			false, 
			nullptr,
			ERootMotionFinishVelocityMode::SetVelocity,
			FVector::ZeroVector, 
			0.0f,
			true);

	if (!Task)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	Task->ReadyForActivation();
}

void UTBGameplayAbility_Roll::RestoreBodyRotation()
{
	ACharacter* Character = RollingCharacter.Get();
	RollingCharacter.Reset();

	if (!Character)
	{
		return;
	}

	if (ATBPlayer* Player = Cast<ATBPlayer>(Character))
	{
		Player->FinishRollBodyRotation(RollRecoveryInterpSpeed, RollRecoveryYawTolerance);
		return;
	}
	
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead))
	{
		return;
	}
	
	Character->bUseControllerRotationYaw = bSavedUseControllerRotationYaw;
}

void UTBGameplayAbility_Roll::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;
	ATBPlayer* Player = Cast<ATBPlayer>(RollingCharacter.Get());
	const bool bBreakRollStealth = bStartedRollStealth && bWasCancelled && !bStealthEligibleMovementCancel;
	bStartedRollStealth = false;
	bStealthEligibleMovementCancel = false;
	// 태스크의 취소 경로는 블렌드아웃 콜백을 해제하므로 배율도 명시적으로 복구
	if (ACharacter* Character = RollingCharacter.Get()) Character->SetAnimRootMotionTranslationScale(1.0f);
	RestoreBodyRotation();

	// 정상 종료·이동 취소는 남은 은신 유지, 다른 행동·강제 중단은 해제
	if (bBreakRollStealth && Player && Player->HasAuthority())
	{
		if (UTBStealthComponent* Stealth = Player->GetStealthComponent()) Stealth->BreakStealth();
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
