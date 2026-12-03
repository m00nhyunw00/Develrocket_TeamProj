#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Action.h"
#include "TimerManager.h"
#include "TBGameplayAbility_HoldAction.generated.h"

class UGameplayEffect;

// 입력을 누르는 동안 효과를 유지하는 공통 어빌리티
UCLASS(Abstract, Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_HoldAction
	: public UTBGameplayAbility_Action
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_HoldAction();

	virtual void ActivateAbility(
		FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	virtual bool CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	// 상태 유지 능력의 Infinite 효과 필수 검증
	bool bRequireStateEffect = true;

	// 입력 유지 중 적용할 Infinite 효과
	UPROPERTY(EditDefaultsOnly, Category = "Hold")
	TSubclassOf<UGameplayEffect> StateEffectClass;

	// 지정 시 서버에서 1초마다 적용할 혈액 소모 Instant 효과
	UPROPERTY(EditDefaultsOnly, Category = "Hold")
	TSubclassOf<UGameplayEffect> PeriodicCostEffectClass;

	// 활성화 시에도 유지 비용을 한 번 적용하여 짧은 반복 입력의 무료 사용 방지
	UPROPERTY(EditDefaultsOnly, Category = "Hold")
	bool bApplyPeriodicCostOnActivate = false;

	// 실제 상태 유지 행동이 시작된 경우의 은신 해제 알림
	virtual bool ShouldNotifyActionStarted() const { return true; }

	virtual bool ShouldWaitForMontageEnd() const override
	{
		return false;
	}

private:
	FActiveGameplayEffectHandle StateEffectHandle;
	FTimerHandle CostTimer;

	// 즉시 비용 옵션에 사용하는 단일 Blood 비용 Spec 생성과 금액 평가
	bool BuildPeriodicBloodCostSpec(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayEffectSpecHandle& OutSpec, float& OutBloodDelta) const;
	void ApplyPeriodicCost();

	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnInterrupted();
};
