#pragma once

#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_MonsterSkill.h"
#include "Components/SkinnedMeshComponent.h"
#include "TBGameplayAbility_Monster_Boom.generated.h"

class UAnimSequenceBase;
class UNiagaraSystem;
class UTBSpawnManagerComponent;
class ATBCharacterBase;

USTRUCT(BlueprintType)
struct FTBMonsterBoomSpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Boom")
	TSubclassOf<AActor> ActorClass;

	UPROPERTY(EditDefaultsOnly, Category = "Boom", meta = (ClampMin = "1", UIMin = "1"))
	int32 Count = 1;
};

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Monster_Boom : public UTBGameplayAbility_MonsterSkill
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Monster_Boom();

	virtual bool CanUseAgainst(const ATBMonster* Monster, const AActor* Target) const override;
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	void JumpForward(const UAnimSequenceBase* Animation);

protected:
	// 블렌드아웃 중 몽타주 중단도 도약을 취소한다.
	virtual bool ShouldAllowMontageInterruptAfterBlendOut() const override { return true; }
	virtual void HandleActionMontageCompleted() override;

	UPROPERTY(EditDefaultsOnly, Category = "Boom|Jump", meta = (ClampMin = "0.05", Units = "s", ToolTip = "Minimum flight time. A higher apex can increase the actual flight time."))
	float JumpTravelTime = 0.55f;

	UPROPERTY(EditDefaultsOnly, Category = "Boom|Jump", meta = (ClampMin = "1.0", Units = "cm", ToolTip = "Minimum jump height above the higher of the takeoff and landing positions."))
	float JumpApexHeight = 140.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Boom", meta = (ClampMin = "1.0", Units = "cm"))
	float ExplosionRadius = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Boom", meta = (ClampMin = "0.0"))
	float ExplosionDamage = 40.f;

	UPROPERTY(EditDefaultsOnly, Category = "Boom", meta = (ToolTip = "One-shot Niagara system played at the explosion location."))
	TObjectPtr<UNiagaraSystem> ExplosionEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Boom", meta = (ClampMin = "1.0", Units = "cm", ToolTip = "Radius the explosion effect covers at scale 1. Effect scale = ExplosionRadius / this value."))
	float ExplosionEffectBaseRadius = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Boom|Spawn", meta = (TitleProperty = "ActorClass", ToolTip = "Spawns the specified number of actors per class around the impact. An empty list uses Spawn Actor Classes."))
	TArray<FTBMonsterBoomSpawnEntry> SpawnEntries;

	UPROPERTY(EditDefaultsOnly, AdvancedDisplay, Category = "Boom|Spawn", meta = (ToolTip = "Existing spawn classes. Each entry spawns one actor when Spawn Entries is empty."))
	TArray<TSubclassOf<AActor>> SpawnActorClasses;

	UPROPERTY(EditDefaultsOnly, Category = "Boom|SmallEye", meta = (ClampMin = "1"))
	int32 SmallEyePoolCapacity = 24;

private:
	UFUNCTION()
	void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	UFUNCTION()
	void RecordImpact(const FHitResult& Hit);

	void Detonate(ATBMonster& Monster, const FHitResult& Impact);
	void SpawnExplosionActors(UWorld& World, UTBSpawnManagerComponent* SpawnManager,
		const FTransform& ImpactTransform, const FVector& SurfaceNormal, const TArray<FTBMonsterBoomSpawnEntry>& Entries) const;

	EVisibilityBasedAnimTickOption OriginalAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	bool bSavedAnimTickOption = false;
	bool bDetonated = false;
	bool bJumped = false;
	TWeakObjectPtr<const ATBCharacterBase> JumpTarget;
	TOptional<FHitResult> BlockingImpact;
};
