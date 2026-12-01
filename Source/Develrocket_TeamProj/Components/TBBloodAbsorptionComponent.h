#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "TBBloodAbsorptionComponent.generated.h"

class ATBPlayer;
class UNiagaraSystem;

UCLASS(ClassGroup = (TB), meta = (BlueprintSpawnableComponent, DisplayName = "Blood Absorption"))
class DEVELROCKET_TEAMPROJ_API UTBBloodAbsorptionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTBBloodAbsorptionComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "1.0", Units = "cm"))
	float TriggerRadius = 420.0f;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ClampMin = "0.1", Units = "s"))
	float FlowDuration = 1.4f;

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (Units = "cm"))
	FVector TargetOffset = FVector(0.0, 0.0, 30.0);

	UPROPERTY(EditAnywhere, Category = "Blood Absorption", meta = (ToolTip = "One-shot Niagara system with User.TrailStart and User.TrailEnd position parameters."))
	TObjectPtr<UNiagaraSystem> TrailSystem;

	TWeakObjectPtr<ATBPlayer> CurrentVisitor;
	double FlowEndTime = 0.0;
};
