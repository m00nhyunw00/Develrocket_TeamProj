#include "AbilitySystem/Abilities/Player/TBGameplayAbility_AutoFire.h"

#include "AbilitySystem/Abilities/TBGameplayAbility_Attack.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Engine/World.h"
#include "GameplayAbilitySpec.h"
#include "TBGameplayTags.h"

namespace
{
	// 실제 발사 간격은 기존 공격 쿨다운으로 제한
	constexpr float FireRetryInterval = 0.01f;
}

UTBGameplayAbility_AutoFire::UTBGameplayAbility_AutoFire()
{
	// 입력 제어와 실제 기본 공격의 태그 분리
	SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat_AutoFire));

	// 탄약·쿨다운·상태 효과는 단발 공격에서만 적용
	bCommitOnActivate = false;
	bRequireStateEffect = false;
}

void UTBGameplayAbility_AutoFire::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// 입력 해제 및 사망·기절·흡혈 중단 태스크 재사용
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!IsActive())
	{
		return;
	}

	// 최초 입력의 취소 창 전환 이후 유지 입력 재시도 예약
	TryFireShot(true);
	ScheduleFireRetry();
}

void UTBGameplayAbility_AutoFire::TryFireShot(bool bInitialRequest)
{
	ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
	UTBAbilitySystemComponent* ASC = Cast<UTBAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo());

	// 소유 클라이언트 한 곳에서만 현재 Avatar의 발사 요청
	if (!IsActive() || !IsValid(Player) || !Player->IsLocallyControlled() || Player->IsActionBlocked()
		|| !IsValid(ASC) || ASC->GetAvatarActor() != Player)
	{
		return;
	}

	FScopedAbilityListLock AbilityListLock(*ASC);
	const FGameplayAbilitySpec* InputSpec = ASC->FindAbilitySpecFromHandle(CurrentSpecHandle);
	if (!InputSpec || !InputSpec->InputPressed || InputSpec->PendingRemove || InputSpec->RemoveAfterActivation
		|| ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_PrimaryAttack))
	{
		return;
	}

	// 동일 태그의 중복 능력과 제어 능력의 자기 재호출 차단
	const FGameplayAbilitySpec* ShotSpec = nullptr;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Spec.Ability || !Spec.Ability->GetAssetTags().HasTagExact(TBGameplayTags::Ability_Combat_PrimaryAttack)
			|| Spec.PendingRemove || Spec.RemoveAfterActivation)
		{
			continue;
		}

		if (ShotSpec || Spec.Handle == CurrentSpecHandle || !Spec.Ability->IsA<UTBGameplayAbility_Attack>())
		{
			return;
		}
		ShotSpec = &Spec;
	}

	if (!ShotSpec)
	{
		return;
	}

	if (bInitialRequest)
	{
		// 처음 누른 입력에 한해서 기존 공격 취소 창 정책 유지
		ASC->TryActivateAbilityByTag(TBGameplayTags::Ability_Combat_PrimaryAttack);
		return;
	}

	// 유지 입력으로 재장전·근접 공격·현재 발사의 후딜 취소 방지
	if (ShotSpec->IsActive() || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Combat))
	{
		return;
	}

	// 발당 비용·쿨다운·강화·예측·서버 판정은 기존 공격 경로 재사용
	ASC->TryActivateAbility(ShotSpec->Handle);
}

void UTBGameplayAbility_AutoFire::OnFireRetry()
{
	TryFireShot(false);
	ScheduleFireRetry();
}

void UTBGameplayAbility_AutoFire::ScheduleFireRetry()
{
	ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	UWorld* World = GetWorld();
	if (!IsActive() || !IsValid(Player) || !Player->IsLocallyControlled() || !World
		|| !IsValid(ASC) || ASC->GetAvatarActor() != Player)
	{
		return;
	}

	const FGameplayAbilitySpec* InputSpec = ASC->FindAbilitySpecFromHandle(CurrentSpecHandle);
	if (!InputSpec || !InputSpec->InputPressed || InputSpec->PendingRemove || InputSpec->RemoveAfterActivation)
	{
		return;
	}

	// 탄약 부족·쿨다운·재장전 중 대기 후 현재 상태로 다시 검사
	World->GetTimerManager().SetTimer(FireRetryTimer, this, &ThisClass::OnFireRetry, FireRetryInterval, false);
}

void UTBGameplayAbility_AutoFire::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	// 입력 해제·강제 중단·능력 제거 시 발사 예약 정리
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FireRetryTimer);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
