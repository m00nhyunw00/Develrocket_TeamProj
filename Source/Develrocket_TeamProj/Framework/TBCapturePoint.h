#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBCapturePoint.generated.h"

class ATBPlayer;
class ATBPlayerState;
class UAudioComponent;
class USoundBase;
class UDecalComponent;
class UNiagaraComponent;
class USceneComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

USTRUCT()
struct FTBCaptureCompletionState
{
	GENERATED_BODY()
	UPROPERTY() double ServerTime = -1.0;
	UPROPERTY() bool bCaptured = false;
	UPROPERTY() bool bHadBeacon = false;
};

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBCapturePoint : public AActor
{
	GENERATED_BODY()

public:
	ATBCapturePoint();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void EnableCityBeacon();
	void SetCityNight(bool bIsNight);
	bool IsConsumed() const { return CompletionState.ServerTime >= 0.0; }
	bool IsPlayerInRange(const ATBPlayer& Player) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<USphereComponent> CaptureSphere;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<UStaticMeshComponent> PointMesh;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<USceneComponent> LightningOrigin;

	UPROPERTY(VisibleAnywhere, Category = "Lightning")
	TObjectPtr<UNiagaraComponent> CaptureLaser;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<UDecalComponent> RangeDecal;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<UStaticMeshComponent> CityBeacon;

	UPROPERTY(EditAnywhere, Category = "Capture Point", meta = (ClampMin = "0.1", Units = "s"))
	float CaptureDuration = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Capture Point", meta = (ClampMin = "1"))
	int32 CaptureScore = 150;

	// 점령 중(번개가 플레이어에게 이어진 동안) 반복할 루프, 점령 완료, 비컨 등장 소리
	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Sound")
	TObjectPtr<USoundBase> ChannelLoopSound;

	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Sound")
	TObjectPtr<USoundBase> CompleteSound;

	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Sound")
	TObjectPtr<USoundBase> BeaconSound;

	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Break")
	TArray<TObjectPtr<UStaticMesh>> BreakFragments;

	// An entry in Break Fragments that stays in place until the debris expires.
	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Break")
	TObjectPtr<UStaticMesh> RemainingBaseMesh;

	UPROPERTY(Replicated)
	TObjectPtr<ATBPlayer> LightningTarget;

	UPROPERTY(ReplicatedUsing = OnRep_Consumed)
	FTBCaptureCompletionState CompletionState;

	UPROPERTY(ReplicatedUsing = OnRep_CityBeacon)
	bool bCityBeaconEnabled = false;

	UFUNCTION()
	void OnRep_CityBeacon();

	UFUNCTION()
	void OnRep_Consumed();

	void RefreshOccupancy();
	ATBPlayer* FindOccupyingPlayer(bool& bContested) const;
	void Consume(ATBPlayerState* PlayerState);
	void AwardCaptureScore();
	void UpdateLightning(const FVector& Start, const FVector& End);
	void StartBreakVisual(double BreakAge);
	void UpdateCompletionVisual();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GlowMaterials;
	TArray<float> BaseEmissiveStrengths;
	bool bBreakVisualStarted = false;

	FTimerHandle OccupancyTimer;
	FTimerHandle RewardTimer;
	TWeakObjectPtr<ATBPlayerState> CapturingPlayerState;
	double CaptureStartedAt = 0.0;
	bool bBreakWhenVacant = false;

	// 점령 중 충전 루프, 번개가 켜진 동안만 재생
	void SetChannelSoundActive(bool bActive);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ChannelSound;
};
