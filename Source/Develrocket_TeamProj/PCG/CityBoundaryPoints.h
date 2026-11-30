#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "CityBoundaryPoints.generated.h"

class UStaticMesh;

UCLASS(BlueprintType, ClassGroup=(Procedural))
class DEVELROCKET_TEAMPROJ_API UCityBoundaryPointsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boundary")
	TObjectPtr<UStaticMesh> BoundaryMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boundary", meta=(ClampMin="0", Units="cm"))
	double FloorEdgeInset = 100.0;

	// Spawn Area가 없는 맵에서 사용하는 기존 20 × 20 Floor의 반경
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boundary", meta=(ClampMin="0", Units="cm"))
	double FallbackSpawnHalfExtent = 10000.0;

#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("CityBoundaryPoints"); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("CityPCG", "CityBoundaryPoints", "City Boundary Points"); }
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return DefaultPointInputPinProperties(); }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override { return DefaultPointOutputPinProperties(); }
	virtual FPCGElementPtr CreateElement() const override;
};
