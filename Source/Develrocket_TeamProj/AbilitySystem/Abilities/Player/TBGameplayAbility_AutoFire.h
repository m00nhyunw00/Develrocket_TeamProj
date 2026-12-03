#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_HoldAction.h"
#include "TBGameplayAbility_AutoFire.generated.h"

// 입력 유지 중 기존 단발 공격의 반복 활성화 요청
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_AutoFire : public UTBGameplayAbility_HoldAction
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_AutoFire();

	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	// 발당 몽타주와 은신 해제는 실제 공격 능력에서 처리
	virtual bool ShouldPlayActionMontagesOnActivate() const override { return false; }
	virtual bool ShouldNotifyActionStarted() const override { return false; }

private:
	// 프레임 지연 시 누적 발사 방지를 위한 단발 재시도 타이머
	FTimerHandle FireRetryTimer;

	void TryFireShot(bool bInitialRequest);
	void OnFireRetry();
	void ScheduleFireRetry();
};
