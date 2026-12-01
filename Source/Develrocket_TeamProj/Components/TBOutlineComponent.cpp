#include "Components/TBOutlineComponent.h"

#include "Character/TBCharacterBase.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Rendering/TBOutlineSubsystem.h"
#include "TimerManager.h"

void UTBOutlineComponent::SetOutlineSuppressed(bool bSuppressed)
{
	if (bOutlineSuppressed == bSuppressed)
	{
		return;
	}

	bOutlineSuppressed = bSuppressed;
	if (bOutlineSuppressed) ClearOutlineReveals();
	RefreshOutline();
}

void UTBOutlineComponent::SetStealthSuppressed(bool bSuppressed)
{
	if (bStealthSuppressed == bSuppressed) return;
	bStealthSuppressed = bSuppressed;
	if (bStealthSuppressed) ClearOutlineReveals();
	RefreshOutline();
}

bool UTBOutlineComponent::CanRevealWithBloodPulse() const
{
	return !bOutlineSuppressed && !bStealthSuppressed
		&& (bDetectableByBloodPulse || (GetOwner() && GetOwner()->IsA<ATBCharacterBase>()));
}

void UTBOutlineComponent::RevealWithBloodPulse(ATBPlayer* Viewer, float Duration)
{
	if (CanRevealWithBloodPulse()) StartReveal(Viewer, Duration, true);
}

void UTBOutlineComponent::RevealInCombat(ATBPlayer* Viewer, float Duration)
{
	StartReveal(Viewer, Duration, false);
}

void UTBOutlineComponent::StartReveal(ATBPlayer* Viewer, float Duration, bool bBloodPulse)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Viewer) || Viewer->GetWorld() != World || !Viewer->IsLocallyControlled()
		|| World->GetNetMode() == NM_DedicatedServer || bOutlineSuppressed || bStealthSuppressed || Duration <= 0.0f)
	{
		return;
	}

	const TWeakObjectPtr<ATBPlayer> ViewerKey(Viewer);
	auto& RevealTimers = bBloodPulse ? BloodPulseRevealTimers : CombatRevealTimers;
	FTimerHandle& Timer = RevealTimers.FindOrAdd(ViewerKey);
	World->GetTimerManager().SetTimer(Timer,
		FTimerDelegate::CreateUObject(this, &ThisClass::ExpireReveal, ViewerKey, bBloodPulse), Duration, false);
	RefreshOutline();
}

void UTBOutlineComponent::ExpireReveal(TWeakObjectPtr<ATBPlayer> Viewer, bool bBloodPulse)
{
	auto& RevealTimers = bBloodPulse ? BloodPulseRevealTimers : CombatRevealTimers;
	RevealTimers.Remove(Viewer);
	RefreshOutline();
}

void UTBOutlineComponent::ClearRevealTimersForViewer(TWeakObjectPtr<ATBPlayer> Viewer)
{
	FTimerHandle BloodPulseTimer;
	FTimerHandle CombatTimer;
	BloodPulseRevealTimers.RemoveAndCopyValue(Viewer, BloodPulseTimer);
	CombatRevealTimers.RemoveAndCopyValue(Viewer, CombatTimer);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BloodPulseTimer);
		World->GetTimerManager().ClearTimer(CombatTimer);
	}
}

void UTBOutlineComponent::ClearOutlineReveals()
{
	if (BloodPulseRevealTimers.IsEmpty() && CombatRevealTimers.IsEmpty()) return;
	if (UWorld* World = GetWorld())
	{
		for (auto& Entry : BloodPulseRevealTimers)
		{
			World->GetTimerManager().ClearTimer(Entry.Value);
		}
		for (auto& Entry : CombatRevealTimers)
		{
			World->GetTimerManager().ClearTimer(Entry.Value);
		}
	}
	BloodPulseRevealTimers.Reset();
	CombatRevealTimers.Reset();
	RefreshOutline();
}

void UTBOutlineComponent::SetOutlineStyle(const FTBOutlineStyle& NewStyle)
{
	Style = NewStyle;
	RefreshOutline();
}

void UTBOutlineComponent::SetOutlineColor(float Red, float Green, float Blue)
{
	if (!FMath::IsFinite(Red) || !FMath::IsFinite(Green) || !FMath::IsFinite(Blue))
	{
		return;
	}

	Style.Color = FLinearColor(FMath::Max(0.0f, Red), FMath::Max(0.0f, Green), FMath::Max(0.0f, Blue), Style.Color.A);
	RefreshOutline();
}

void UTBOutlineComponent::OnRegister()
{
	Super::OnRegister();
	RefreshOutline();
}

void UTBOutlineComponent::OnUnregister()
{
	ClearOutlineReveals();
	if (UTBOutlineSubsystem* Subsystem = UWorld::GetSubsystem<UTBOutlineSubsystem>(GetWorld()))
	{
		Subsystem->RemoveOutline(this);
	}
	Super::OnUnregister();
}

#if WITH_EDITOR
void UTBOutlineComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	RefreshOutline();
	Super::PostEditChangeProperty(Event);
}
#endif

void UTBOutlineComponent::RefreshOutline()
{
	AActor* Owner = GetOwner();
	if (!IsRegistered() || !IsValid(Owner))
	{
		return;
	}

	UTBOutlineSubsystem* Subsystem = UWorld::GetSubsystem<UTBOutlineSubsystem>(GetWorld());
	if (!Subsystem)
	{
		return;
	}

	if (bOutlineSuppressed || bStealthSuppressed || (BloodPulseRevealTimers.IsEmpty() && CombatRevealTimers.IsEmpty()))
	{
		Subsystem->RemoveOutline(this);
		return;
	}

	UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(TargetMesh.GetComponent(Owner));
	if (TargetMesh == FComponentReference{} && !Cast<USkeletalMeshComponent>(Mesh))
	{
		if (USkeletalMeshComponent* SkeletalMesh = Owner->FindComponentByClass<USkeletalMeshComponent>())
		{
			Mesh = SkeletalMesh;
		}
		else if (!Cast<UStaticMeshComponent>(Mesh))
		{
			Mesh = Owner->FindComponentByClass<UStaticMeshComponent>();
		}
	}

	if (IsValid(Mesh) && (Mesh->IsA<USkeletalMeshComponent>() || Mesh->IsA<UStaticMeshComponent>()))
	{
		TArray<TWeakObjectPtr<ATBPlayer>> BloodPulseViewers;
		if (CanRevealWithBloodPulse()) BloodPulseRevealTimers.GenerateKeyArray(BloodPulseViewers);
		TArray<TWeakObjectPtr<ATBPlayer>> CombatViewers;
		CombatRevealTimers.GenerateKeyArray(CombatViewers);
		Subsystem->SetOutline(this, Mesh, Style, MoveTemp(BloodPulseViewers), MoveTemp(CombatViewers));
	}
	else
	{
		Subsystem->RemoveOutline(this);
	}
}
