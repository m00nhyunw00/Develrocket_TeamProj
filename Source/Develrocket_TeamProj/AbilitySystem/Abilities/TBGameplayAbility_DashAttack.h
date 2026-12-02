#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Melee.h"
#include "TBGameplayAbility_DashAttack.generated.h"

class ATBAmanai;
class APlayerController;
class UAbilitySystemComponent;

// 시선 방향으로 돌진하며 기존 근접 트레이스로 피해를 주는 이동기
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_DashAttack : public UTBGameplayAbility_Melee
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_DashAttack();

	// 새로운 질풍참 실행의 쿨타임 추적 상태 초기화
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	// 3인칭 Melee Trace 시작 프레임에 호출
	void StartDashFromMeleeTrace(ATBAmanai& Character);

	virtual void EndAbility(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	// 쿨타임 적용과 이번 실행의 효과 핸들 저장
	virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) const override;

	// 질풍참 직접 처치 시 쿨타임 초기화
	virtual void OnMeleeTargetKilled(AActor* KilledTarget) override;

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

	// 질풍참으로 처치했을 때 남은 쿨타임 제거 여부
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Dash")
	bool bResetCooldownOnKill = false;

private:
	// const 함수인 ApplyCooldown에서 저장하는 서버 측 추적 핸들
	mutable FActiveGameplayEffectHandle DashCooldownHandle;

	// 한 번의 질풍참에서 중복 초기화 방지
	bool bCooldownResetThisActivation = false;

	// 발동 순간의 시선 방향. 이번 돌진을 시작하면 소비한다.
	FVector PendingDashDirection = FVector::ZeroVector;

	// 이번 실행에서 시선 입력 잠금을 추가한 원래 컨트롤러
	TWeakObjectPtr<APlayerController> DashLookController;
	bool bOwnsDashLookInputLock = false;

	// 돌진 종료 또는 어빌리티 취소 시 복구할 캐릭터
	TWeakObjectPtr<ATBAmanai> DashingCharacter;

	// 캐릭터 교체·소멸 이후에도 이번 실행의 Cue를 제거할 ASC
	TWeakObjectPtr<UAbilitySystemComponent> DashVisualASC;

	// 설정 변경과 무관하게 실제 추가한 Cue만 제거하기 위한 태그
	FGameplayTag ActiveDashVisualCueTag;

	// 정상 완료·취소 경로에서 중복 호출 가능한 돌진 Cue 정리
	void StopDashVisual();

	// 다른 시스템의 잠금 횟수를 유지하며 이번 실행의 시선 잠금만 해제
	void ReleaseDashLookInput();

	UFUNCTION()
	void FinishDashTravel();
};
