#pragma once

#include "Components/ActorComponent.h"
#include "TBPoolStateComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UNiagaraSystem;
class UAnimMontage;

USTRUCT()
struct FTBPoolActivationState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bActive = true;

	UPROPERTY()
	uint32 Generation = 0;

	UPROPERTY()
	float DissolveDuration = 1.f;

	UPROPERTY()
	bool bCorpseSettling = false;
};

// Created by the spawn manager on pooled actors, including Blueprint-only actors.
UCLASS()
class UTBPoolStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTBPoolStateComponent();
	void SetPoolActive(bool bActive);
	bool IsPoolActive() const { return PoolState.bActive; }
	uint32 GetPoolGeneration() const { return PoolState.Generation; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	bool SupportsDissolve() const;
	float GetDissolveDuration() const { return PoolState.DissolveDuration; }
	void SetDissolveDuration(float Duration) { PoolState.DissolveDuration = FMath::Max(0.05f, Duration); }
	void StartDeathSettlement();
	void ResetDeathSettlement();
	void WatchDeathMontage(UAnimMontage* Montage);
	void FinishDissolve();

private:
	UFUNCTION()
	void OnRep_PoolState(FTBPoolActivationState PreviousState);

	void ApplyPoolState();
	void ApplyDeathSettlement(bool bCorpseSettling);
	void CheckDeathMontage();
	void BeginDissolve(bool bAppearing);
	void UpdateDissolveMaterials();
	void SpawnDissolveBoundarySparks(float Progress);

	UPROPERTY(ReplicatedUsing=OnRep_PoolState)
	FTBPoolActivationState PoolState;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> DissolveSources;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> DissolveVariants;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ActiveDissolveMaterials;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterialOverrides;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> DissolveMesh;
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> DissolveBoundaryEffect;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> WatchedDeathMontage;
	FTimerHandle DeathMontageTimer;
	float DissolveElapsed = 0.f;
	float NextBoundarySparkTime = 0.f;
	int32 BoundarySampleIndex = 0;
	bool bDissolveAppearing = false;

	bool bAppliedInactive = false;
	bool bRestoreCollision = false;
	bool bRestoreActorTick = false;
	bool bRestoreMovementTick = false;
	bool bRestoreMeshTick = false;
};
