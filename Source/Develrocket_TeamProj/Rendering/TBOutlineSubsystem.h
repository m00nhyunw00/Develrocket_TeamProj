#pragma once

#include "Math/Float16Color.h"
#include "Subsystems/WorldSubsystem.h"
#include "TBOutlineSubsystem.generated.h"

class UTBOutlineComponent;
class UPrimitiveComponent;
class UMaterialInterface;
class ATBPlayer;
struct FTBOutlineStyle;

/** Allocates world stencil IDs and supplies styles for an individual viewer. */
UCLASS()
class UTBOutlineSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 StencilCount = 256;

	UTBOutlineSubsystem();
	void SetOutline(UTBOutlineComponent* Component, UPrimitiveComponent* Mesh, const FTBOutlineStyle& Style,
		TArray<TWeakObjectPtr<ATBPlayer>> BloodPulseViewers, TArray<TWeakObjectPtr<ATBPlayer>> CombatViewers = {});
	void RemoveOutline(UTBOutlineComponent* Component);
	void ClearViewer(ATBPlayer* Viewer);
	bool GetViewStyles(ATBPlayer* Viewer, TArray<FFloat16Color>& OutStyles) const;
	UMaterialInterface* GetOutlineMaterial() const { return OutlineMaterial; }
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	// Reserve the high half of the stencil range for this effect.
	static constexpr int32 FirstOutlineStencil = 128;

	struct FOutlineEntry
	{
		TWeakObjectPtr<UPrimitiveComponent> Mesh;
		int32 Stencil = 0;
		int32 PreviousStencil = 0;
		bool bPreviouslyRenderedCustomDepth = false;
		FFloat16Color Style;
		TArray<TWeakObjectPtr<ATBPlayer>> BloodPulseViewers;
		TArray<TWeakObjectPtr<ATBPlayer>> CombatViewers;
	};

	void RestoreMesh(const FOutlineEntry& Entry);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OutlineMaterial;

	TMap<UTBOutlineComponent*, FOutlineEntry> Outlines;
	TBitArray<> UsedStencils;
};
