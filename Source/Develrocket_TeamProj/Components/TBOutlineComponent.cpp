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
	if (bOutlineSuppressed) ClearBloodPulseReveal();
	RefreshOutline();
}

void UTBOutlineComponent::SetStealthSuppressed(bool bSuppressed)
{
	if (bStealthSuppressed == bSuppressed) return;
	bStealthSuppressed = bSuppressed;
	if (bStealthSuppressed) ClearBloodPulseReveal();
	RefreshOutline();
}

bool UTBOutlineComponent::CanRevealWithBloodPulse() const
{
	return !bOutlineSuppressed && !bStealthSuppressed
		&& (bDetectableByBloodPulse || (GetOwner() && GetOwner()->IsA<ATBCharacterBase>()));
}

void UTBOutlineComponent::RevealWithBloodPulse(ATBPlayer* Viewer, float Duration)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Viewer) || Viewer->GetWorld() != World || !Viewer->IsLocallyControlled()
		|| World->GetNetMode() == NM_DedicatedServer || !CanRevealWithBloodPulse() || Duration <= 0.0f)
	{
		return;
	}

	const TWeakObjectPtr<ATBPlayer> ViewerKey(Viewer);
	FTimerHandle& Timer = BloodPulseRevealTimers.FindOrAdd(ViewerKey);
	World->GetTimerManager().SetTimer(Timer,
		FTimerDelegate::CreateUObject(this, &ThisClass::ExpireBloodPulseReveal, ViewerKey), Duration, false);
	RefreshOutline();
}

void UTBOutlineComponent::ExpireBloodPulseReveal(TWeakObjectPtr<ATBPlayer> Viewer)
{
	BloodPulseRevealTimers.Remove(Viewer);
	RefreshOutline();
}

void UTBOutlineComponent::ClearBloodPulseReveal()
{
	if (BloodPulseRevealTimers.IsEmpty()) return;
	if (UWorld* World = GetWorld())
	{
		for (auto& Entry : BloodPulseRevealTimers)
		{
			World->GetTimerManager().ClearTimer(Entry.Value);
		}
	}
	BloodPulseRevealTimers.Reset();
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
	ClearBloodPulseReveal();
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

	if (BloodPulseRevealTimers.IsEmpty() || !CanRevealWithBloodPulse())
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
		TArray<TWeakObjectPtr<ATBPlayer>> Viewers;
		BloodPulseRevealTimers.GenerateKeyArray(Viewers);
		Subsystem->SetOutline(this, Mesh, Style, MoveTemp(Viewers));
	}
	else
	{
		Subsystem->RemoveOutline(this);
	}
}
