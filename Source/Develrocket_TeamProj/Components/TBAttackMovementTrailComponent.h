#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_AttackVisual.h"
#include "TBAttackMovementTrailComponent.generated.h"

class ATBPlayer;
class UAbilitySystemComponent;
class UNiagaraComponent;

// 지속 Cue의 실행별 Niagara와 이동 방향·강화 색상 관리
UCLASS(Transient)
class DEVELROCKET_TEAMPROJ_API UTBAttackMovementTrailComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTBAttackMovementTrailComponent();

	bool Start(ATBPlayer* Player, const FTBAttackMovementTrailSettings& InSettings);
	void StopEmission();
	bool IsEmitting() const { return bEmitting; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	FTBAttackMovementTrailSettings Settings;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveEffect = nullptr;

	TWeakObjectPtr<ATBPlayer> SourcePlayer;
	TWeakObjectPtr<UAbilitySystemComponent> SourceASC;
	FQuat TravelRotation = FQuat::Identity;
	float FadeElapsed = 0.0f;
	bool bEmitting = false;

	// 제자리 회전과 독립적인 실제 수평 이동 방향 및 방출량 갱신
	void UpdateTrail();
	void ClearTrail();
};
