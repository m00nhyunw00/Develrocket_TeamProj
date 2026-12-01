#pragma once

#include "Camera/CameraModifier.h"
#include "Math/Float16Color.h"
#include "TBBloodPulseCameraModifier.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;
class UTBOutlineSubsystem;

UCLASS()
class UTBBloodPulseCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

protected:
	virtual void ModifyPostProcess(float DeltaTime, float& BlendWeight, FPostProcessSettings& Settings) override;

private:
	bool UpdateOutlineMaterial(UTBOutlineSubsystem& Subsystem);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OutlineMID;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> StyleTexture;

	TArray<FFloat16Color> ViewStyles;
	TArray<FFloat16Color> UploadedStyles;
};
