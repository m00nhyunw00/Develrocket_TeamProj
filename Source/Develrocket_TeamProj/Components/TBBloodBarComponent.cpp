#include "Components/TBBloodBarComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "Components/TBStealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"
#include "UI/TBOverheadBloodBarWidget.h"

UTBBloodBarComponent::UTBBloodBarComponent()
{
	SetIsReplicatedByDefault(true);
	SetWidgetSpace(EWidgetSpace::Screen);
	SetDrawSize(FVector2D(120.0f, 12.0f));
	SetRelativeLocation(FVector(0.0f, 0.0f, 120.0f));
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetWidgetClass(UTBOverheadBloodBarWidget::StaticClass());
	SetVisibility(false);
}

void UTBBloodBarComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UTBBloodBarComponent, LastAttackedTarget, COND_OwnerOnly);
}

void UTBBloodBarComponent::RecordAttackedTarget(AActor* Target)
{
	APawn* Owner = Cast<APawn>(GetOwner());
	APlayerController* PlayerController = IsValid(Owner) ? Cast<APlayerController>(Owner->GetController()) : nullptr;
	if (bOwnerDead || !IsValid(Owner) || !Owner->HasAuthority() || !IsValid(PlayerController) || !IsValid(Target) || Owner == Target) return;
	const UTBBloodBarComponent* TargetBar = Target->FindComponentByClass<UTBBloodBarComponent>();
	if (!TargetBar || TargetBar->bOwnerDead) return;
	LastAttackedTarget = Target;
	Owner->ForceNetUpdate();
	if (PlayerController->IsLocalController() && GetNetMode() != NM_DedicatedServer) OnRep_LastAttackedTarget();
}

void UTBBloodBarComponent::ClearAttackedTarget()
{
	const bool bHadTarget = LastAttackedTarget != nullptr;
	LastAttackedTarget = nullptr;
	OnRep_LastAttackedTarget();
	if (AActor* Owner = GetOwner(); bHadTarget && IsValid(Owner) && Owner->HasAuthority())
	{
		Owner->ForceNetUpdate();
	}
}

void UTBBloodBarComponent::SetOwnerDead(bool bDead)
{
	if (bOwnerDead == bDead) return;
	bOwnerDead = bDead;
	if (bOwnerDead) ClearSelectionsForOwner();
}

void UTBBloodBarComponent::ClearSelectionsForOwner()
{
	SetLocallySelected(false);
	AActor* Target = GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(Target) || !Target->HasAuthority() || !World) return;

	// 사망하거나 풀에서 재사용되는 대상에 대한 선택 해제
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		APawn* PlayerPawn = IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
		UTBBloodBarComponent* PlayerBar = IsValid(PlayerPawn) ? PlayerPawn->FindComponentByClass<UTBBloodBarComponent>() : nullptr;
		if (!PlayerBar || PlayerBar->LastAttackedTarget != Target) continue;
		PlayerBar->ClearAttackedTarget();
	}
}

void UTBBloodBarComponent::OnRep_LastAttackedTarget()
{
	if (UTBBloodBarComponent* Previous = PreviouslySelectedBar.Get()) Previous->SetLocallySelected(false);
	PreviouslySelectedBar.Reset();
	if (!bOwnerDead && IsValid(LastAttackedTarget))
	{
		if (UTBBloodBarComponent* TargetBar = LastAttackedTarget->FindComponentByClass<UTBBloodBarComponent>())
		{
			PreviouslySelectedBar = TargetBar;
			TargetBar->SetLocallySelected(true);
		}
	}
}

void UTBBloodBarComponent::SetLocallySelected(bool bSelected)
{
	bSelected = bSelected && !bOwnerDead;
	bLocallySelected = bSelected;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(VisibilityTimer);
		if (bSelected)
		{
			World->GetTimerManager().SetTimer(VisibilityTimer, this, &ThisClass::UpdateBarVisibility,
				FMath::Max(0.05f, VisibilityCheckInterval), true);
		}
	}
	if (bSelected) RefreshBloodBar();
	else SetVisibility(false);
}

void UTBBloodBarComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshBloodBar();
}

void UTBBloodBarComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTBBloodBarComponent* Previous = PreviouslySelectedBar.Get()) Previous->SetLocallySelected(false);
	PreviouslySelectedBar.Reset();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(VisibilityTimer);
	UnbindAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTBBloodBarComponent::BindAbilitySystem(UAbilitySystemComponent* InASC)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (BoundASC.Get() == InASC && BloodChangedHandle.IsValid() && MaxBloodChangedHandle.IsValid()
		&& DeadTagChangedHandle.IsValid() && StealthTagChangedHandle.IsValid())
	{
		RefreshBloodBar();
		return;
	}
	UnbindAbilitySystem();
	if (!IsValid(InASC) || !InASC->HasAttributeSetForAttribute(UTBAttributeSetBase::GetBloodAttribute())
		|| !InASC->HasAttributeSetForAttribute(UTBAttributeSetBase::GetMaxBloodAttribute())) return;
	BoundASC = InASC;
	BloodChangedHandle = InASC->GetGameplayAttributeValueChangeDelegate(UTBAttributeSetBase::GetBloodAttribute()).AddUObject(this, &ThisClass::HandleBloodChanged);
	MaxBloodChangedHandle = InASC->GetGameplayAttributeValueChangeDelegate(UTBAttributeSetBase::GetMaxBloodAttribute()).AddUObject(this, &ThisClass::HandleBloodChanged);
	// 체력이 남아 있어도 사망 상태가 적용되면 즉시 표시를 갱신합니다.
	DeadTagChangedHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleVisibilityTagChanged);
	StealthTagChangedHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Stealthed, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleVisibilityTagChanged);
	RefreshBloodBar();
}

void UTBBloodBarComponent::UnbindAbilitySystem()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UTBAttributeSetBase::GetBloodAttribute()).Remove(BloodChangedHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UTBAttributeSetBase::GetMaxBloodAttribute()).Remove(MaxBloodChangedHandle);
		ASC->UnregisterGameplayTagEvent(DeadTagChangedHandle, TBGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved);
		ASC->UnregisterGameplayTagEvent(StealthTagChangedHandle, TBGameplayTags::State_Stealthed, EGameplayTagEventType::NewOrRemoved);
	}
	BoundASC.Reset();
	BloodChangedHandle.Reset();
	MaxBloodChangedHandle.Reset();
	DeadTagChangedHandle.Reset();
	StealthTagChangedHandle.Reset();
	if (UTBOverheadBloodBarWidget* BloodWidget = Cast<UTBOverheadBloodBarWidget>(GetUserWidgetObject()))
	{
		BloodWidget->SetBlood(0.0f, 0.0f);
	}
	SetVisibility(false);
}

void UTBBloodBarComponent::HandleBloodChanged(const FOnAttributeChangeData& Data)
{
	RefreshBloodBar();
}

void UTBBloodBarComponent::HandleVisibilityTagChanged(FGameplayTag Tag, int32 NewCount)
{
	UpdateBarVisibility();
}

void UTBBloodBarComponent::RefreshBloodBar()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UAbilitySystemComponent* ASC = BoundASC.Get();
	if (!IsValid(ASC)) { SetVisibility(false); return; }
	InitWidget();
	UTBOverheadBloodBarWidget* BloodWidget = Cast<UTBOverheadBloodBarWidget>(GetUserWidgetObject());
	if (!BloodWidget) { SetVisibility(false); return; }
	const float Blood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
	const float MaxBlood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetMaxBloodAttribute());
	BloodWidget->SetBlood(Blood, MaxBlood);
	UpdateBarVisibility();
}

void UTBBloodBarComponent::UpdateBarVisibility()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UWorld* World = GetWorld();
	AActor* Target = GetOwner();
	UAbilitySystemComponent* ASC = BoundASC.Get();
	APlayerController* Viewer = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* ViewerPawn = IsValid(Viewer) ? Viewer->GetPawn() : nullptr;
	const UTBStealthComponent* Stealth = IsValid(Target) ? Target->FindComponentByClass<UTBStealthComponent>() : nullptr;
	// 피해 갱신과 가시성 타이머에서도 은신 및 복귀 페이드 중 혈액바 노출 방지
	const bool bStealthSuppressed = Stealth && (Stealth->IsStealthed() || Stealth->GetStealthVisibility() < 1.0f);
	if (!bLocallySelected || !World || !IsValid(Target) || Target->IsHidden() || !IsValid(ASC) || !IsValid(Viewer)
		|| bStealthSuppressed || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stealthed)
		|| ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead)
		|| ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) <= 0.0f
		|| ASC->GetNumericAttribute(UTBAttributeSetBase::GetMaxBloodAttribute()) <= 0.0f
		|| !GetUserWidgetObject())
	{
		SetVisibility(false);
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Viewer->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector TargetLocation = Target->GetActorLocation();
	if (FVector::DotProduct(ViewRotation.Vector(), TargetLocation - ViewLocation) <= 0.0f)
	{
		SetVisibility(false);
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BloodBarVisibility), false);
	Query.AddIgnoredActor(Target);
	if (ViewerPawn) Query.AddIgnoredActor(ViewerPawn);
	const bool bObstructed = World->LineTraceTestByChannel(ViewLocation, TargetLocation, ECC_Visibility, Query);
	SetVisibility(!bObstructed);
}
