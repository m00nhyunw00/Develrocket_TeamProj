#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Action.h"
#include "TBGameplayAbility_Roll.generated.h"

class ACharacter;

// 이동 입력 방향으로 몸을 돌려 앞구르기하는 이동기
// 카메라·1인칭 메시는 컨트롤러 회전을 따르므로 시야는 유지된다
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Roll : public UTBGameplayAbility_Action
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Roll();

	// 서버가 ANS 이동 취소를 검증한 경우에만 종료 후 은신 허용
	void MarkMovementCancelForStealth() { bStealthEligibleMovementCancel = true; }

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void OnActionCommitted() override;

	// 장애물이 없을 때 이동할 거리(cm)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Roll", meta = (ClampMin = "1.0", Units = "cm"))
	float RollDistance = 500.0f;

	// 전체 거리를 이동하는 데 걸리는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Roll", meta = (ClampMin = "0.01", Units = "s"))
	float RollDuration = 0.25f;

	// 구르기 시작 시 이동 방향으로 몸체를 정렬하는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Roll", meta = (ClampMin = "0.01", Units = "s"))
	float RollStartRotationDuration = 0.1f;

	// 구르기 종료 후 시선 방향으로 몸체가 복귀하는 보간 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Roll", meta = (ClampMin = "0.1"))
	float RollRecoveryInterpSpeed = 12.0f;

	// 컨트롤러 회전 추종을 다시 시작할 잔여 각도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Roll", meta = (ClampMin = "0.01", ClampMax = "5.0", Units = "deg"))
	float RollRecoveryYawTolerance = 1.0f;

private:
	TWeakObjectPtr<ACharacter> RollingCharacter;
	
	bool bSavedUseControllerRotationYaw = true;
	bool bStealthEligibleMovementCancel = false;
	
	void RestoreBodyRotation();
};
