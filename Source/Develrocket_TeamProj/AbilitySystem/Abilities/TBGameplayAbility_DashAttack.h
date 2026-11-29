#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Melee.h"
#include "TBGameplayAbility_DashAttack.generated.h"

class ATBAmanai;
class UAbilitySystemComponent;

// 시선 방향으로 돌진하며 기존 근접 트레이스로 피해를 주는 이동기
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_DashAttack : public UTBGameplayAbility_Melee
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_DashAttack();

	// 3인칭 Melee Trace 시작 프레임에 호출
	void StartDashFromMeleeTrace(ATBAmanai& Character);

	virtual void EndAbility(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void OnActionCommitted() override;

	// 준비 동작을 제외한 실제 돌진 구간에서만 공격 Cue 실행
	virtual bool ShouldExecuteAttackVisualOnCommit() const override
	{
		return false;
	}

	// 장애물이 없을 때 이동할 거리(cm)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Dash", meta = (ClampMin = "1.0", Units = "cm"))
	float DashDistance = 750.0f;

	// 전체 거리를 이동하는 데 걸리는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Dash", meta = (ClampMin = "0.01", Units = "s"))
	float DashDuration = 0.25f;

private:
	// 발동 순간의 시선 방향. 이번 돌진을 시작하면 소비한다.
	FVector PendingDashDirection = FVector::ZeroVector;

	// 돌진 종료 또는 어빌리티 취소 시 복구할 캐릭터
	TWeakObjectPtr<ATBAmanai> DashingCharacter;

	// 캐릭터 교체·소멸 이후에도 이번 실행의 Cue를 제거할 ASC
	TWeakObjectPtr<UAbilitySystemComponent> DashVisualASC;

	// 설정 변경과 무관하게 실제 추가한 Cue만 제거하기 위한 태그
	FGameplayTag ActiveDashVisualCueTag;

	// 정상 완료·취소 경로에서 중복 호출 가능한 돌진 Cue 정리
	void StopDashVisual();

	UFUNCTION()
	void FinishDashTravel();
};
