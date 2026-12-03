#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TBSpawnManagerComponent.generated.h"

class ATBLevelManager;
class ATBMonster;
class ACityLayoutCoordinator;
class UNiagaraSystem;
struct FTBSpawnPoolConfig;

UCLASS(ClassGroup=(Spawn))
class DEVELROCKET_TEAMPROJ_API UTBSpawnManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTBSpawnManagerComponent();
	// 도시 생성 완료 후 서버에서 호출하여 풀별 스폰 검사 타이머를 시작합니다.
	void StartSpawning();

	// 사용 중인 액터를 비활성화해 원래 풀의 재사용 대기 목록으로 옮깁니다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Spawn|Pool")
	bool ReturnToPool(AActor* Actor);

	// Notify the owning pool that an actor died. Returns false for non-pooled actors.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Spawn|Pool")
	static bool NotifyActorDied(AActor* Actor);
	static bool ReturnActorToPool(AActor* Actor);
	static UTBSpawnManagerComponent* FindForActor(AActor* Actor);
	AActor* SpawnSummonedMonster(TSubclassOf<AActor> ActorClass, const FTransform& Transform,
		float Scale, float WalkSpeedMultiplier, int32 PoolCapacity);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<struct FStreamableHandle> HunterPhaseAssetLoad;
	UPROPERTY(EditAnywhere, Category="Spawn|Day Hunter")
	TSubclassOf<ATBMonster> DayHunterClass;

	UPROPERTY(EditAnywhere, Category="Spawn|Day Hunter")
	TObjectPtr<UNiagaraSystem> DayHunterSpawnEffect;

	UPROPERTY(EditAnywhere, Category="Spawn|Day Hunter")
	TObjectPtr<UNiagaraSystem> DayHunterDespawnEffect;

	UPROPERTY(EditAnywhere, Category="Spawn|Day Hunter", meta=(ClampMin="0.0", Units="s"))
	float DayHunterSpawnDelay = 1.0f;

	UPROPERTY(EditAnywhere, Category="Spawn|Day Hunter", meta=(ClampMin="0.0", Units="s"))
	float DayHunterDespawnDelay = 1.0f;

	void UpdateDayHunters(bool bIsNight, int32 PlayerCount, double Now);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDayHunterEffect(UNiagaraSystem* Effect, FVector Location, AActor* AttachActor);

	TArray<TWeakObjectPtr<ATBMonster>> DayHunters;
	TMap<TWeakObjectPtr<ATBMonster>, double> DayHunterDespawnTimes;
	TOptional<FTransform> PendingDayHunterSpawn;
	double DayHunterSpawnTime = 0.0;
	double NextDayHunterAttemptTime = 0.0;

	AActor* ActivateFromPool(int32 PoolIndex, const FTransform& Transform, TOptional<float> SummonScale = {},
		float SummonWalkSpeedMultiplier = 1.0f);

	// 풀별 수량과 다음 시도 시각을 확인하고 재사용하거나 새로 생성합니다.
	void UpdatePools();

	// Find a valid floor and NavMesh location for each pool actor.
	bool FindSpawnTransform(const FTBSpawnPoolConfig& Entry, FTransform& OutTransform) const;

	// 런타임 풀 데이터를 소유한 레벨 매니저를 참조합니다.
	UPROPERTY(Transient)
	TObjectPtr<ATBLevelManager> PoolOwner;
	UPROPERTY(Transient)
	TObjectPtr<ACityLayoutCoordinator> City;
	// 런타임 풀의 인덱스별 다음 스폰 시도 시각입니다.
	TArray<double> NextSpawnTimes;
	FTimerHandle UpdateTimer;
	TMap<TWeakObjectPtr<AActor>, FTimerHandle> PendingReturns;
	TMap<TWeakObjectPtr<AActor>, FTimerHandle> DissolvingReturns;
};
