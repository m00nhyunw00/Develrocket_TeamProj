#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TBBloodAbsorptionComponent.generated.h"

class UMaterialInterface;
class USoundBase;
class USplineMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (TB), meta = (BlueprintSpawnableComponent, DisplayName = "Blood Absorption"))
class DEVELROCKET_TEAMPROJ_API UTBBloodAbsorptionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTBBloodAbsorptionComponent();
	void PlayScoreAbsorption(const FVector& Source, int32 FragmentCount, float Duration, double ServerStart);
	float GetFlowDuration() const { return FMath::Max(FlowDuration, 0.1f); }
	static float GetFragmentTravelTime(float Duration) { return Duration * 0.6f; }
	static float GetFragmentDelay(int32 Index, int32 Count, float Duration)
	{
		return (Duration - GetFragmentTravelTime(Duration)) * (Count > 1 ? static_cast<float>(Index) / (Count - 1) : 0.f);
	}
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "0.1", Units = "s"))
	float FlowDuration = 1.4f;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (Units = "cm"))
	FVector TargetOffset = FVector(0.0, 0.0, 30.0);

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "0.0", Units = "cm"))
	float CurveSpread = 96.0f;

	// 점수 피가 빨려 들어오기 시작할 때 소리
	UPROPERTY(EditAnywhere, Category = "Blood Absorption|Sound")
	TObjectPtr<USoundBase> AbsorbSound;

	struct FFragment
	{
		TWeakObjectPtr<UStaticMeshComponent> Head;
		TWeakObjectPtr<USplineMeshComponent> Trail;
		FVector LaunchOffset;
		FVector FirstBend;
		FVector SecondBend;
		float Delay;
		float TravelTime;
		double Length;
		double Width;
	};

	struct FFlow
	{
		FVector Source;
		TArray<FFragment> Fragments;
		float Duration;
		float Age = 0.0f;
	};

	void UpdateFlow(const FFlow& Flow, const FVector& Target);
	void ClearFlow(const FFlow& Flow);

	UPROPERTY()
	TObjectPtr<UStaticMesh> FragmentMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> TrailMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FragmentMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> TrailMaterial;

	TArray<FFlow> ActiveFlows;
};
