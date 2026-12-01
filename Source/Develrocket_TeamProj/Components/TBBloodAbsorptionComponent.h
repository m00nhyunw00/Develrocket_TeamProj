#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TBBloodAbsorptionComponent.generated.h"

class ATBPlayer;
class UMaterialInterface;
class USplineMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (TB), meta = (BlueprintSpawnableComponent, DisplayName = "Blood Absorption"))
class DEVELROCKET_TEAMPROJ_API UTBBloodAbsorptionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTBBloodAbsorptionComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "1.0", Units = "cm"))
	float TriggerRadius = 420.0f;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "0.1", Units = "s"))
	float FlowDuration = 1.4f;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (Units = "cm"))
	FVector TargetOffset = FVector(0.0, 0.0, 30.0);

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "1", ClampMax = "32"))
	int32 FragmentCount = 12;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "0.0", Units = "cm"))
	float CurveSpread = 96.0f;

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

	void StartFlow(const FVector& Source, const FVector& Target);
	void UpdateFlow(float DeltaTime, const FVector& Source, const FVector& Target);
	void ClearFlow();

	UPROPERTY()
	TObjectPtr<UStaticMesh> FragmentMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> TrailMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FragmentMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> TrailMaterial;

	TWeakObjectPtr<ATBPlayer> CurrentVisitor;
	TArray<FFragment> Fragments;
	float FlowAge = 0.0f;
};
