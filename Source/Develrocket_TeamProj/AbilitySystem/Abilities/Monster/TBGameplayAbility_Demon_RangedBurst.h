#pragma once

#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_MonsterSkill.h"
#include "TBGameplayAbility_Demon_RangedBurst.generated.h"

class UNiagaraSystem;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Demon_RangedBurst : public UTBGameplayAbility_MonsterSkill
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Demon_RangedBurst();
	virtual bool CanUseAgainst(const ATBMonster* Monster, const AActor* Target) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual const FGameplayTagContainer& GetConfiguredSkillCooldownTags() const override;
	virtual bool ShouldWaitForMontageEnd() const override { return false; }

private:
	void FireNextShot();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UNiagaraSystem> ProjectileEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true", ClampMin = "0.1"))
	float ShotDamage = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", Units = "cm/s"))
	float ProjectileSpeed = 1800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "s"))
	float FirstShotDelay = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true", ClampMin = "1", ClampMax = "16"))
	int32 ShotsPerBurst = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Demon|Ranged Burst", meta = (AllowPrivateAccess = "true", ClampMin = "0.05", Units = "s"))
	float ShotInterval = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "Demon|Ranged Burst")
	FName MuzzleSocket;

	TWeakObjectPtr<AActor> ShotTarget;
	FTimerHandle ShotTimer;
	int32 ShotsRemaining = 0;
};
