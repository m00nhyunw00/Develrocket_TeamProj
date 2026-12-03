#include "AbilitySystem/TBAbilitySystemComponent.h"

#include "Abilities/GameplayAbility.h"
#include "Abilities/TBGameplayAbility_Action.h"
#include "Abilities/Player/TBGameplayAbility_Empower.h"
#include "Abilities/Player/TBGameplayAbility_Roll.h"
#include "Character/Player/TBPlayer.h"
#include "TBGameplayTags.h"

void UTBAbilitySystemComponent::AddCharacterAbilities(const TArray<TSubclassOf<UGameplayAbility>>& StartupAbilities)
{
	// Ability 부여는 서버에서만 수행
	if (!IsOwnerActorAuthoritative())
	{
		return;
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : StartupAbilities)
	{
		if (!AbilityClass)
		{
			continue;
		}

		// 기본 Ability의 동일 클래스 중복 부여 방지
		if (FindAbilitySpecFromClass(AbilityClass))
		{
			continue;
		}

		FGameplayAbilitySpec AbilitySpec(AbilityClass, 1, INDEX_NONE, GetOwnerActor());

		const FGameplayAbilitySpecHandle SpecHandle = GiveAbility(AbilitySpec);

		if (SpecHandle.IsValid())
		{
			StartupAbilityHandles.Add(SpecHandle);
		}
	}
}

void UTBAbilitySystemComponent::RemoveCharacterAbilities()
{
	if (!IsOwnerActorAuthoritative())
	{
		return;
	}

	// 제거 콜백과 부여 기록 분리
	const TArray<FGameplayAbilitySpecHandle> HandlesToRemove = StartupAbilityHandles;
	StartupAbilityHandles.Reset();

	for (const FGameplayAbilitySpecHandle& SpecHandle : HandlesToRemove)
	{
		if (FindAbilitySpecFromHandle(SpecHandle))
		{
			ClearAbility(SpecHandle);
		}
	}
}

bool UTBAbilitySystemComponent::TryActivateAbilityByTag(const FGameplayTag& AbilityTag)
{
	if (!AbilityTag.IsValid() || !GetAvatarActor())
	{
		return false;
	}

	if (RequestActionTransition(AbilityTag, false))
	{
		return true;
	}

	const FGameplayTagContainer AbilityTags(AbilityTag);
	return TryActivateAbilitiesByTag(AbilityTags);
}

void UTBAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag, bool bAllowActionTransition)
{
	ABILITYLIST_SCOPE_LOCK();

	for (FGameplayAbilitySpec& Spec : GetActivatableAbilities())
	{
		if (!Spec.Ability || !Spec.Ability->GetAssetTags().HasTagExact(InputTag))
		{
			continue;
		}

		Spec.InputPressed = true;

		// ServerOnly 강화는 클라이언트의 Spec.IsActive()로 토글 상태를 판단하지 않음
		if (InputTag == TBGameplayTags::Ability_Combat_Skill2 && Cast<UTBGameplayAbility_Empower>(Spec.Ability))
		{
			ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActor());
			if (!IsValid(Player) || (!Player->IsLocallyControlled() && !IsOwnerActorAuthoritative())
				|| Spec.PendingRemove || Spec.RemoveAfterActivation)
			{
				return;
			}

			FGameplayAbilitySpecHandle SourceHandle;
			FPredictionKey SourcePredictionKey;
			if (UTBGameplayAbility_Action* Action = Cast<UTBGameplayAbility_Action>(GetAnimatingAbility()))
			{
				if (Action->CanCancelByInput(InputTag, false))
				{
					SourceHandle = Action->GetCurrentAbilitySpecHandle();
					SourcePredictionKey = Action->GetCurrentActivationInfo().GetActivationPredictionKey();
				}
			}

			// Off를 공격 전환이나 신규 비용 검사보다 먼저 서버에서 처리
			ServerRequestEmpowerToggle(Player, Spec.Handle, SourceHandle, SourcePredictionKey);
			return;
		}

		if (bAllowActionTransition && RequestActionTransition(InputTag, false))
		{
			return;
		}

		if (!Spec.IsActive())
		{
			TryActivateAbility(Spec.Handle);
		}

		return;
	}
}

void UTBAbilitySystemComponent::ServerRequestEmpowerToggle_Implementation(ATBPlayer* RequestAvatar,
	FGameplayAbilitySpecHandle TargetHandle, FGameplayAbilitySpecHandle SourceHandle,
	FPredictionKey SourcePredictionKey)
{
	ABILITYLIST_SCOPE_LOCK();

	ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActor());
	FGameplayAbilitySpec* TargetSpec = FindAbilitySpecFromHandle(TargetHandle);
	if (!IsOwnerActorAuthoritative() || !IsValid(Player) || Player != RequestAvatar
		|| !AbilityActorInfo.IsValid() || AbilityActorInfo->AvatarActor.Get() != Player
		|| !TargetSpec || TargetSpec->PendingRemove || TargetSpec->RemoveAfterActivation
		|| !Cast<UTBGameplayAbility_Empower>(TargetSpec->Ability)
		|| !TargetSpec->Ability->GetAssetTags().HasTagExact(TBGameplayTags::Ability_Combat_Skill2))
	{
		return;
	}

	UTBGameplayAbility_Empower* Empower = Cast<UTBGameplayAbility_Empower>(TargetSpec->GetPrimaryInstance());
	if (Empower && Empower->IsActive())
	{
		// 현재 공격·몽타주에는 관여하지 않고 강화 효과와 지속 비용만 종료
		Empower->EndAbility(TargetHandle, Empower->GetCurrentActorInfo(), Empower->GetCurrentActivationInfo(), true, false);
		return;
	}

	if (Player->IsActionBlocked())
	{
		return;
	}

	if (SourceHandle.IsValid())
	{
		UTBGameplayAbility_Action* Action = Cast<UTBGameplayAbility_Action>(GetAnimatingAbility());
		if (!Action || Action->GetCurrentAbilitySpecHandle() != SourceHandle
			|| !(Action->GetCurrentActivationInfo().GetActivationPredictionKey() == SourcePredictionKey)
			|| !Action->CanCancelByInput(TBGameplayTags::Ability_Combat_Skill2, false))
		{
			return;
		}

		UGameplayAbility* TargetAbility = Empower ? Empower : TargetSpec->Ability.Get();
		// 기존 ANS 전환과 동일하게 비용·쿨타임을 확인한 뒤 현재 실행 취소
		if (!TargetAbility->CheckCooldown(TargetHandle, AbilityActorInfo.Get())
			|| !TargetAbility->CheckCost(TargetHandle, AbilityActorInfo.Get())
			|| IsAbilityInputBlocked(TargetSpec->InputID))
		{
			return;
		}

		Action->CancelAbility(SourceHandle, Action->GetCurrentActorInfo(), Action->GetCurrentActivationInfo(), true);
		if (Action->IsActive())
		{
			return;
		}
	}

	// 종료 콜백에서 Avatar나 부여된 능력이 변경되었을 가능성 재확인
	TargetSpec = FindAbilitySpecFromHandle(TargetHandle);
	if (GetAvatarActor() != RequestAvatar || Player->IsActionBlocked()
		|| !TargetSpec || TargetSpec->PendingRemove || TargetSpec->RemoveAfterActivation)
	{
		return;
	}

	// 비활성 On 요청에만 GAS의 시작 비용·쿨타임 및 상태 조건 적용
	TryActivateAbility(TargetHandle);
}

void UTBAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

	for (FGameplayAbilitySpec& Spec : GetActivatableAbilities())
	{
		if (!Spec.Ability || !Spec.Ability->GetAssetTags().HasTagExact(InputTag))
		{
			continue;
		}

		Spec.InputPressed = false;

		if (!Spec.IsActive())
		{
			continue;
		}

		UGameplayAbility* Instance = Spec.GetPrimaryInstance();
		if (!Instance)
		{
			continue;
		}

		const FPredictionKey PredictionKey = Instance->GetCurrentActivationInfo().GetActivationPredictionKey();

		AbilitySpecInputReleased(Spec);

		// WaitInputRelease에 알림
		// 해당 태스크가 소유 클라이언트의 해제를 서버에도 전달
		InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputReleased, Spec.Handle, PredictionKey);
	}
}

bool UTBAbilitySystemComponent::RequestActionTransition(const FGameplayTag& InputTag, bool bMovementInput)
{
	ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActor());
	UTBGameplayAbility_Action* Action = Cast<UTBGameplayAbility_Action>(GetAnimatingAbility());

	if (!Player || !Player->IsLocallyControlled()
		|| Player->IsActionBlocked()
		|| !Action
		|| !Action->CanCancelByInput(InputTag, bMovementInput))
	{
		return false;
	}

	ServerRequestActionTransition(
		Player,
		Action->GetCurrentAbilitySpecHandle(),
		Action->GetCurrentActivationInfo().GetActivationPredictionKey(),
		InputTag,
		bMovementInput);

	return true;
}

void UTBAbilitySystemComponent::ServerRequestActionTransition_Implementation(ATBPlayer* RequestAvatar,
	FGameplayAbilitySpecHandle SourceHandle, FPredictionKey SourcePredictionKey, FGameplayTag InputTag,
	bool bMovementInput)
{
    ABILITYLIST_SCOPE_LOCK();

    ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActor());
    UTBGameplayAbility_Action* Action =
        Cast<UTBGameplayAbility_Action>(GetAnimatingAbility());

    // 이전 캐릭터 또는 이전 실행에서 늦게 도착한 요청 제외
    if (!Player || Player != RequestAvatar || Player->IsActionBlocked()
        || !Action
        || Action->GetCurrentAbilitySpecHandle() != SourceHandle
        || !(Action->GetCurrentActivationInfo().GetActivationPredictionKey()
            == SourcePredictionKey)
        || !Action->CanCancelByInput(InputTag, bMovementInput))
    {
        return;
    }

    FGameplayAbilitySpecHandle TargetHandle;

    if (!bMovementInput)
    {
        for (FGameplayAbilitySpec& Spec : GetActivatableAbilities())
        {
            if (!Spec.Ability || Spec.PendingRemove
                || Spec.RemoveAfterActivation
                || !Spec.Ability->GetAssetTags().HasTagExact(InputTag))
            {
                continue;
            }

            // 별도로 실행 중인 어빌리티의 중복 발동 제외
            if (Spec.IsActive() && Spec.Handle != SourceHandle)
            {
                return;
            }

            UGameplayAbility* TargetAbility = Spec.GetPrimaryInstance();
            if (!TargetAbility)
            {
                TargetAbility = Spec.Ability;
            }

            // 현재 동작을 끝내기 전 쿨다운·자원 확인
            if (!TargetAbility->CheckCooldown(Spec.Handle, AbilityActorInfo.Get())
                || !TargetAbility->CheckCost(Spec.Handle, AbilityActorInfo.Get())
                || IsAbilityInputBlocked(Spec.InputID))
            {
                return;
            }

            TargetHandle = Spec.Handle;
            break;
        }

        if (!TargetHandle.IsValid())
        {
            return;
        }
    }

    // 이동 취소와 공격·스킬 전환을 구분하여 구르기 중 시작한 은신 유지 판정
    if (bMovementInput)
    {
        if (UTBGameplayAbility_Roll* Roll = Cast<UTBGameplayAbility_Roll>(Action)) Roll->MarkMovementCancelForStealth();
    }

    // 서버에서 검증한 현재 실행 인스턴스만 취소
    Action->CancelAbility(
        SourceHandle,
        Action->GetCurrentActorInfo(),
        Action->GetCurrentActivationInfo(),
        true);

    if (Action->IsActive())
    {
        return;
    }

    if (TargetHandle.IsValid())
    {
        // GAS의 활성화 조건 재검사 및 후속 어빌리티 실행
        TryActivateAbility(TargetHandle);
    }
}

