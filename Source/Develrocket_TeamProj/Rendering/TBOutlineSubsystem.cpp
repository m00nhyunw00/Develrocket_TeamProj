#include "Rendering/TBOutlineSubsystem.h"

#include "Character/Player/TBPlayer.h"
#include "Components/PrimitiveComponent.h"
#include "Components/TBOutlineComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UTBOutlineSubsystem::UTBOutlineSubsystem()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/_Assets/Materials/PostProcess/M_PP_SkeletalOutline.M_PP_SkeletalOutline"));
	OutlineMaterial = Material.Object;
	UsedStencils.Init(false, StencilCount);
}

bool UTBOutlineSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UTBOutlineSubsystem::SetOutline(UTBOutlineComponent* Component, UPrimitiveComponent* Mesh,
	const FTBOutlineStyle& Style, TArray<TWeakObjectPtr<ATBPlayer>> BloodPulseViewers,
	TArray<TWeakObjectPtr<ATBPlayer>> CombatViewers)
{
	if (GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FOutlineEntry* Entry = Outlines.Find(Component);
	if (Entry && Entry->Mesh.Get() != Mesh)
	{
		RemoveOutline(Component);
		Entry = nullptr;
	}
	if (!Entry)
	{
		for (const auto& Pair : Outlines)
		{
			if (Pair.Value.Mesh.Get() == Mesh)
			{
				return;
			}
		}

		int32 Stencil = FirstOutlineStencil;
		while (Stencil < StencilCount && UsedStencils[Stencil])
		{
			++Stencil;
		}
		if (Stencil == StencilCount)
		{
			UE_LOG(LogTemp, Warning, TEXT("Outline: no free stencil ID for %s"), *GetNameSafe(Mesh));
			return;
		}

		Entry = &Outlines.Add(Component, {Mesh, Stencil, Mesh->CustomDepthStencilValue, Mesh->bRenderCustomDepth != 0, {}, {}, {}});
		UsedStencils[Stencil] = true;
		Mesh->SetCustomDepthStencilValue(Stencil);
		Mesh->SetRenderCustomDepth(true);
	}

	const float Radius = FMath::Clamp(Style.Thickness, 1, 4);
	FLinearColor PackedStyle = Style.Color.GetClamped(0.0f, 65504.0f);
	PackedStyle.A = Radius;
	Entry->Style = FFloat16Color(PackedStyle);
	Entry->BloodPulseViewers = MoveTemp(BloodPulseViewers);
	Entry->CombatViewers = MoveTemp(CombatViewers);
}

bool UTBOutlineSubsystem::GetViewStyles(ATBPlayer* Viewer, TArray<FFloat16Color>& OutStyles) const
{
	OutStyles.Reset();
	const TWeakObjectPtr<ATBPlayer> ViewerKey(Viewer);
	for (const auto& Pair : Outlines)
	{
		const FOutlineEntry& Entry = Pair.Value;
		if (!Entry.Mesh.IsValid()) continue;
		const bool bBloodPulse = Entry.BloodPulseViewers.Contains(ViewerKey);
		if (!bBloodPulse && !Entry.CombatViewers.Contains(ViewerKey)) continue;
		if (OutStyles.IsEmpty())
		{
			OutStyles.Init(FFloat16Color(FLinearColor::Transparent), StencilCount);
		}
		OutStyles[Entry.Stencil] = Entry.Style;
		// The material uses negative radii for outlines visible through walls.
		if (bBloodPulse) OutStyles[Entry.Stencil].A = -Entry.Style.A.GetFloat();
	}
	return !OutStyles.IsEmpty();
}

void UTBOutlineSubsystem::RemoveOutline(UTBOutlineComponent* Component)
{
	FOutlineEntry Entry;
	if (Outlines.RemoveAndCopyValue(Component, Entry))
	{
		RestoreMesh(Entry);
		UsedStencils[Entry.Stencil] = false;
	}
}

void UTBOutlineSubsystem::ClearViewer(ATBPlayer* Viewer)
{
	const TWeakObjectPtr<ATBPlayer> ViewerKey(Viewer);
	for (auto It = Outlines.CreateIterator(); It; ++It)
	{
		FOutlineEntry& Entry = It.Value();
		const int32 BloodPulseRemoved = Entry.BloodPulseViewers.Remove(ViewerKey);
		const int32 CombatRemoved = Entry.CombatViewers.Remove(ViewerKey);
		if (BloodPulseRemoved == 0 && CombatRemoved == 0) continue;

		It.Key()->ClearRevealTimersForViewer(ViewerKey);
		if (Entry.BloodPulseViewers.IsEmpty() && Entry.CombatViewers.IsEmpty())
		{
			RestoreMesh(Entry);
			UsedStencils[Entry.Stencil] = false;
			It.RemoveCurrent();
		}
	}
}

void UTBOutlineSubsystem::RestoreMesh(const FOutlineEntry& Entry)
{
	if (UPrimitiveComponent* Mesh = Entry.Mesh.Get(); Mesh && Mesh->CustomDepthStencilValue == Entry.Stencil)
	{
		Mesh->SetCustomDepthStencilValue(Entry.PreviousStencil);
		Mesh->SetRenderCustomDepth(Entry.bPreviouslyRenderedCustomDepth);
	}
}

void UTBOutlineSubsystem::Deinitialize()
{
	for (const auto& Pair : Outlines)
	{
		RestoreMesh(Pair.Value);
	}
	Outlines.Reset();
	UsedStencils.Reset();
	Super::Deinitialize();
}
