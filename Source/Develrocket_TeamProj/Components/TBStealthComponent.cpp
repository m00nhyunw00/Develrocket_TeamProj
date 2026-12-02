#include "Components/TBStealthComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_BloodPulse.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Empower.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_HoldAction.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Roll.h"
#include "Character/Player/TBPlayer.h"
#include "Components/DecalComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBOutlineComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystemComponent.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"

namespace
{
	const FName StealthVisibilityParameter(TEXT("StealthVisibility"));

	bool IsStealthBreakingAbility(const UGameplayAbility* Ability)
	{
		return Ability && (Ability->GetAssetTags().HasTag(TBGameplayTags::Ability_Combat)
			|| Ability->GetAssetTags().HasTag(TBGameplayTags::Ability_Interaction));
	}
}

UTBStealthComponent::UTBStealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UTBStealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTBStealthComponent, bStealthActive);
}

float UTBStealthComponent::GetFirstPersonVisibility() const
{
	const float MinimumVisibility = FMath::IsFinite(FirstPersonStealthVisibility) ? FMath::Clamp(FirstPersonStealthVisibility, 0.0f, 1.0f) : 0.3f;
	return FMath::Lerp(MinimumVisibility, 1.0f, StealthVisibility);
}

void UTBStealthComponent::InitializeAbilitySystem(UAbilitySystemComponent* InASC)
{
	if (BoundASC.Get() == InASC || !IsValid(InASC) || InASC->GetAvatarActor() != GetOwner()) return;
	UninitializeAbilitySystem();
	BoundASC = InASC;
	if (GetOwner()->HasAuthority())
	{
		AbilityCommittedHandle = InASC->AbilityCommittedCallbacks.AddUObject(this, &ThisClass::HandleAbilityCommitted);
		DeadTagHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleBlockingTagChanged);
		StunnedTagHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Stunned, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleBlockingTagChanged);
	}
	if (bStealthActive) BeginFade();
}

void UTBStealthComponent::UninitializeAbilitySystem()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(StealthTimer);
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		ASC->AbilityCommittedCallbacks.Remove(AbilityCommittedHandle);
		ASC->RegisterGameplayTagEvent(TBGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
		ASC->RegisterGameplayTagEvent(TBGameplayTags::State_Stunned, EGameplayTagEventType::NewOrRemoved).Remove(StunnedTagHandle);
		if (bOwnsStealthTag)
		{
			ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Stealthed, 1, EGameplayTagReplicationState::TagOnly);
			ASC->RemoveGameplayCue(TBGameplayTags::GameplayCue_Player_Stealth);
			if (AActor* ASCOwner = ASC->GetOwner()) ASCOwner->ForceNetUpdate();
		}
	}
	bOwnsStealthTag = false;
	BoundASC.Reset();
	AbilityCommittedHandle.Reset();
	DeadTagHandle.Reset();
	StunnedTagHandle.Reset();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		bStealthActive = false;
		GetOwner()->ForceNetUpdate();
	}
	RestoreVisuals();
}

bool UTBStealthComponent::HasBlockingAction(const UTBGameplayAbility_Roll* AllowedRoll) const
{
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	if (!ASC) return true;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		// 검증된 은신 시작 주체의 실행 Spec만 제외
		if (AllowedRoll && Spec.Handle == AllowedRoll->GetCurrentAbilitySpecHandle()) continue;
		// 이미 사용한 강화 버프와 탐지 파동의 잔여 지속 시간은 새 행동으로 취급하지 않음
		if (Spec.Ability && (Spec.Ability->IsA<UTBGameplayAbility_Empower>() || Spec.Ability->IsA<UTBGameplayAbility_BloodPulse>())) continue;
		if (Spec.IsActive() && IsStealthBreakingAbility(Spec.Ability)) return true;
	}
	return false;
}

void UTBStealthComponent::StartStealth()
{
	StartStealthInternal(nullptr);
}

void UTBStealthComponent::StartStealthForRoll(const UTBGameplayAbility_Roll* Roll)
{
	UAbilitySystemComponent* ASC = BoundASC.Get();
	if (!IsValid(Roll) || !Roll->IsActive() || !IsValid(ASC)
		|| ASC->GetAvatarActor() != GetOwner()
		|| Roll->GetAvatarActorFromActorInfo() != GetOwner()
		|| Roll->GetAbilitySystemComponentFromActorInfo() != ASC) return;

	const FGameplayAbilitySpecHandle Handle = Roll->GetCurrentAbilitySpecHandle();
	if (!Handle.IsValid()) return;
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
	if (!Spec || !Spec->IsActive() || Spec->PendingRemove || Spec->RemoveAfterActivation
		|| Spec->GetPrimaryInstance() != Roll) return;

	StartStealthInternal(Roll);
}

void UTBStealthComponent::StartStealthInternal(const UTBGameplayAbility_Roll* AllowedRoll)
{
	ATBPlayer* Player = Cast<ATBPlayer>(GetOwner());
	UAbilitySystemComponent* ASC = BoundASC.Get();
	if (!Player || !Player->HasAuthority() || Player->IsDead() || !GetWorld()
		|| !ASC || ASC->GetAvatarActor() != Player || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned)
		|| HasBlockingAction(AllowedRoll)) return;

	bStealthActive = true;
	if (!bOwnsStealthTag)
	{
		bOwnsStealthTag = true;
		ASC->AddLooseGameplayTag(TBGameplayTags::State_Stealthed, 1, EGameplayTagReplicationState::TagOnly);
		// 은신 시작·해제 소리는 GameplayCue(GC_Player_Stealth)가 담당, 복제는 GAS가 처리
		ASC->AddGameplayCue(TBGameplayTags::GameplayCue_Player_Stealth);
		if (AActor* ASCOwner = ASC->GetOwner()) ASCOwner->ForceNetUpdate();
	}
	const float Duration = FMath::IsFinite(StealthDuration) && StealthDuration > 0.0f ? StealthDuration : 2.0f;
	GetWorld()->GetTimerManager().SetTimer(StealthTimer, this, &ThisClass::BreakStealth, Duration, false);
	BeginFade();
	Player->ForceNetUpdate();
}

void UTBStealthComponent::BreakStealth()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(StealthTimer);
	if (bOwnsStealthTag)
	{
		bOwnsStealthTag = false;
		if (UAbilitySystemComponent* ASC = BoundASC.Get())
		{
			ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Stealthed, 1, EGameplayTagReplicationState::TagOnly);
			ASC->RemoveGameplayCue(TBGameplayTags::GameplayCue_Player_Stealth);
			if (AActor* ASCOwner = ASC->GetOwner()) ASCOwner->ForceNetUpdate();
		}
	}
	if (!bStealthActive) return;
	bStealthActive = false;
	BeginFade();
	GetOwner()->ForceNetUpdate();
}

void UTBStealthComponent::HandleAbilityCommitted(UGameplayAbility* Ability)
{
	// 효과 적용·구르기 시작 검증이 Commit 뒤에 있는 액션은 성공한 자식에서 알림
	if (!Ability || Ability->IsA<UTBGameplayAbility_HoldAction>() || Ability->IsA<UTBGameplayAbility_Empower>() || Ability->IsA<UTBGameplayAbility_Roll>()) return;
	NotifyActionStarted(Ability);
}

void UTBStealthComponent::NotifyActionStarted(UGameplayAbility* Ability)
{
	// 단순 입력이나 활성화 전 검사가 아니라 실제 시작이 확정된 행동만 해제
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	if (bStealthActive && ASC && ASC->GetAvatarActor() == GetOwner() && IsStealthBreakingAbility(Ability)
		&& Ability->GetAbilitySystemComponentFromActorInfo() == ASC) BreakStealth();
}

void UTBStealthComponent::HandleBlockingTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0) BreakStealth();
}

void UTBStealthComponent::OnRep_StealthActive()
{
	BeginFade();
}

void UTBStealthComponent::BeginFade()
{
	if (!GetOwner()) return;
	if (GetNetMode() == NM_DedicatedServer)
	{
		if (UTBOutlineComponent* Outline = GetOwner()->FindComponentByClass<UTBOutlineComponent>()) Outline->SetStealthSuppressed(bStealthActive);
		return;
	}
	CaptureVisuals();
	if (UTBOutlineComponent* Outline = GetOwner()->FindComponentByClass<UTBOutlineComponent>()) Outline->SetStealthSuppressed(true);
	// 해제 또는 재진입 시 진행 중인 표시 값에서 새 목표까지 보간
	FadeStartVisibility = StealthVisibility;
	FadeTargetVisibility = bStealthActive ? 0.0f : 1.0f;
	FadeElapsed = 0.0f;
	SetComponentTickEnabled(true);
	ApplyVisibility();
}

void UTBStealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	CaptureVisuals();
	FadeElapsed += FMath::Max(DeltaTime, 0.0f);
	const float Duration = FMath::IsFinite(FadeDuration) && FadeDuration > 0.0f ? FadeDuration : 0.15f;
	const float Alpha = FMath::Clamp(FadeElapsed / Duration, 0.0f, 1.0f);
	const float SmoothAlpha = Alpha * Alpha * (3.0f - 2.0f * Alpha);
	StealthVisibility = FMath::Lerp(FadeStartVisibility, FadeTargetVisibility, SmoothAlpha);
	ApplyVisibility();
	if (!bStealthActive && Alpha >= 1.0f) RestoreVisuals();
}

void UTBStealthComponent::CaptureVisuals()
{
	if (!GetOwner()) return;
	const ATBPlayer* Player = Cast<ATBPlayer>(GetOwner());
	const USkeletalMeshComponent* FirstPersonMesh = Player && Player->IsLocallyControlled() ? Player->GetFirstPersonMesh() : nullptr;
	TArray<USceneComponent*> Components;
	GetOwner()->GetComponents<USceneComponent>(Components, true);
	for (USceneComponent* Component : Components)
	{
		if (!IsValid(Component) || VisualStates.ContainsByPredicate([Component](const FTBStealthVisualState& State) { return State.Component == Component; })) continue;
		UMeshComponent* Mesh = Cast<UMeshComponent>(Component);
		const bool bEffect = Component->IsA<UFXSystemComponent>() || Component->IsA<UWidgetComponent>() || Component->IsA<UDecalComponent>();
		if (!Mesh && !bEffect) continue;

		FTBStealthVisualState& State = VisualStates.AddDefaulted_GetRef();
		State.Component = Component;
		State.bWasVisible = Component->GetVisibleFlag();
		State.bFirstPersonVisual = FirstPersonMesh && (Component == FirstPersonMesh || Component->IsAttachedTo(FirstPersonMesh));
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			State.bCastShadow = Primitive->CastShadow;
			State.bRenderCustomDepth = Primitive->bRenderCustomDepth;
			Primitive->SetCastShadow(false);
			Primitive->SetRenderCustomDepth(false);
		}
		if (USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(Component))
		{
			State.AnimTickOption = static_cast<uint8>(SkeletalMesh->VisibilityBasedAnimTickOption);
			// 렌더링을 숨겨도 몽타주 노티파이와 피격 본 위치 갱신 유지
			SkeletalMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		if (Mesh && !bEffect)
		{
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				UMaterialInterface* Original = Mesh->GetMaterial(Index);
				State.OriginalMaterials.Add(Original);
				UMaterialInstanceDynamic* OriginalDynamic = Cast<UMaterialInstanceDynamic>(Original);
				UMaterialInterface* Parent = OriginalDynamic ? OriginalDynamic->Parent.Get() : Original;
				UMaterialInstanceDynamic* Dynamic = Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
				State.DynamicMaterials.Add(Dynamic);
				if (Dynamic)
				{
					if (OriginalDynamic) Dynamic->CopyInterpParameters(OriginalDynamic);
					Dynamic->SetScalarParameterValue(StealthVisibilityParameter, State.bFirstPersonVisual ? GetFirstPersonVisibility() : StealthVisibility);
					Mesh->SetMaterial(Index, Dynamic);
				}
			}
		}
	}
}

void UTBStealthComponent::ApplyVisibility()
{
	for (FTBStealthVisualState& State : VisualStates)
	{
		USceneComponent* Component = State.Component.Get();
		if (!Component) continue;
		const float Visibility = State.bFirstPersonVisual ? GetFirstPersonVisibility() : StealthVisibility;
		for (UMaterialInstanceDynamic* Material : State.DynamicMaterials)
		{
			if (Material) Material->SetScalarParameterValue(StealthVisibilityParameter, Visibility);
		}
		// 완전히 사라진 상태만 렌더링 숨김. 캡슐·메시 충돌 및 HiddenInGame은 변경하지 않음
		const bool bMeshVisible = State.DynamicMaterials.Num() > 0 && (State.bFirstPersonVisual || Visibility > 0.0f);
		Component->SetVisibility(State.bWasVisible && bMeshVisible, false);
	}
}

void UTBStealthComponent::RestoreVisuals()
{
	for (FTBStealthVisualState& State : VisualStates)
	{
		USceneComponent* Component = State.Component.Get();
		if (!Component) continue;
		if (UMeshComponent* Mesh = Cast<UMeshComponent>(Component))
		{
			for (int32 Index = 0; Index < State.DynamicMaterials.Num(); ++Index)
			{
				if (Mesh->GetMaterial(Index) == State.DynamicMaterials[Index]) Mesh->SetMaterial(Index, State.OriginalMaterials[Index]);
			}
		}
		Component->SetVisibility(State.bWasVisible, false);
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			Primitive->SetCastShadow(State.bCastShadow);
			Primitive->SetRenderCustomDepth(State.bRenderCustomDepth);
		}
		if (USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(Component))
		{
			SkeletalMesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(State.AnimTickOption);
		}
	}
	VisualStates.Reset();
	StealthVisibility = 1.0f;
	FadeStartVisibility = FadeTargetVisibility = 1.0f;
	SetComponentTickEnabled(false);
	if (GetOwner())
	{
		if (UTBOutlineComponent* Outline = GetOwner()->FindComponentByClass<UTBOutlineComponent>()) Outline->SetStealthSuppressed(false);
	}
}

void UTBStealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeAbilitySystem();
	Super::EndPlay(EndPlayReason);
}
