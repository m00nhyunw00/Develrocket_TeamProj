#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBCapturePoint.generated.h"

class ATBPlayer;
class ATBPlayerState;
class UInstancedStaticMeshComponent;
class USceneComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;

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
	bool IsConsumed() const { return ConsumedServerTime >= 0.0; }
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
	TObjectPtr<UInstancedStaticMeshComponent> LightningSegments;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<UInstancedStaticMeshComponent> RangeRing;

	UPROPERTY(VisibleAnywhere, Category = "Capture Point")
	TObjectPtr<UStaticMeshComponent> CityBeacon;

	UPROPERTY(EditAnywhere, Category = "Capture Point", meta = (ClampMin = "0.1", Units = "s"))
	float CaptureDuration = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Capture Point", meta = (ClampMin = "1"))
	int32 CaptureScore = 150;

	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Break")
	TArray<TObjectPtr<UStaticMesh>> BreakFragments;

	// An entry in Break Fragments that stays in place until the debris expires.
	UPROPERTY(EditDefaultsOnly, Category = "Capture Point|Break")
	TObjectPtr<UStaticMesh> RemainingBaseMesh;

	UPROPERTY(EditAnywhere, Category = "Lightning")
	FLinearColor LightningColor = FLinearColor(1.0f, 0.035f, 0.065f);

	UPROPERTY(EditAnywhere, Category = "Lightning", meta = (ClampMin = "0.0"))
	float LightningIntensity = 12.0f;

	UPROPERTY(Replicated)
	TObjectPtr<ATBPlayer> LightningTarget;

	UPROPERTY(ReplicatedUsing = OnRep_Consumed)
	double ConsumedServerTime = -1.0;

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

	FTimerHandle OccupancyTimer;
	FTimerHandle RewardTimer;
	TWeakObjectPtr<ATBPlayerState> CapturingPlayerState;
	double CaptureStartedAt = 0.0;
	bool bBreakWhenVacant = false;
};
