#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Action.h"
#include "TBGameplayAbility_Reload.generated.h"

class UTBPlayerAttributeSet;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Reload : public UTBGameplayAbility_Action
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Reload();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 현재 혈액과 탄창 여유로 장전할 수 있는 탄 수
	// bIgnoreBloodCost가 true면(로비) 혈액과 무관하게 빈 탄창만큼
	int32 GetReloadableRounds(const UTBPlayerAttributeSet& Attributes, bool bIgnoreBloodCost = false) const;

	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	// 탄약 한 발을 장전할 때 소모하는 혈액
	UPROPERTY(EditDefaultsOnly, Category = "Reload", meta = (ClampMin = "1"))
	int32 BloodCostPerRound = 1;

	virtual void HandleActionMontageCompleted() override;
};
