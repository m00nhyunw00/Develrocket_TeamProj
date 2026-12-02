#include "Components/TBAttackMovementTrailComponent.h"

#include "AbilitySystemComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TBGameplayTags.h"

namespace
{
	const FName SpeedParameter(TEXT("User.Speed"));
	const FName SpawnRateParameter(TEXT("User.SpawnRateScale"));
	const FName FadeParameter(TEXT("User.Fade"));
	const FName TravelDirectionParameter(TEXT("User.TravelDirection"));
}

UTBAttackMovementTrailComponent::UTBAttackMovementTrailComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

bool UTBAttackMovementTrailComponent::Start(ATBPlayer* Player, const FTBAttackMovementTrailSettings& InSettings)
{
	if (!IsValid(Player) || Player != GetOwner() || Player->GetNetMode() == NM_DedicatedServer
		|| !IsValid(Player->GetRootComponent()) || Player->IsDead()
		|| !IsValid(InSettings.Attachment.NormalSystem.Get())
		|| !FMath::IsFinite(InSettings.MinimumSpeed) || InSettings.MinimumSpeed < 0.0f
		|| !FMath::IsFinite(InSettings.FullSpeed) || InSettings.FullSpeed <= InSettings.MinimumSpeed
		|| !FMath::IsFinite(InSettings.Attachment.TrailFadeOutDuration) || InSettings.Attachment.TrailFadeOutDuration < 0.0f
		|| InSettings.Attachment.LocationOffset.ContainsNaN() || InSettings.Attachment.RotationOffset.ContainsNaN()
		|| InSettings.Attachment.EffectScale.ContainsNaN())
	{
		return false;
	}

	ClearTrail();
	Settings = InSettings;
	SourcePlayer = Player;
	SourceASC = Player->GetAbilitySystemComponent();
	TravelRotation = FRotator(0.0f, Player->GetActorRotation().Yaw, 0.0f).Quaternion();

	// 1인칭 팔이 아닌 캐릭터 루트에 부착, 입자 자체는 월드 공간에 잔류
	ActiveEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(
		Settings.Attachment.NormalSystem.Get(), Player->GetRootComponent(), NAME_None,
		Settings.Attachment.LocationOffset, Settings.Attachment.RotationOffset, Settings.Attachment.EffectScale,
		EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, false, false);
	if (!IsValid(ActiveEffect))
	{
		ClearTrail();
		return false;
	}

	ActiveEffect->SetUsingAbsoluteRotation(true);
	ActiveEffect->SetCastShadow(false);
	ActiveEffect->AddTickPrerequisiteComponent(this);
	bEmitting = true;
	FadeElapsed = 0.0f;
	UpdateTrail();
	if (!ActiveEffect->IsActive())
	{
		ActiveEffect->Activate(true);
	}
	SetComponentTickEnabled(true);
	return true;
}

void UTBAttackMovementTrailComponent::UpdateTrail()
{
	ATBPlayer* Player = SourcePlayer.Get();
	if (!bEmitting || !IsValid(Player) || !IsValid(ActiveEffect))
	{
		return;
	}

	// Pawn·PlayerState 복제 도착 순서가 달라도 준비된 ASC를 한 번 연결
	if (!SourceASC.IsValid())
	{
		SourceASC = Player->GetAbilitySystemComponent();
	}
	const UAbilitySystemComponent* ASC = SourceASC.Get();
	const bool bEnhanced = ASC && ASC->GetAvatarActor() == Player && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered);
	UNiagaraSystem* DesiredSystem = bEnhanced && IsValid(Settings.EnhancedSystem.Get())
		? Settings.EnhancedSystem.Get() : Settings.Attachment.NormalSystem.Get();
	const bool bSystemChanged = ActiveEffect->GetAsset() != DesiredSystem;
	if (bSystemChanged)
	{
		// 현재 상태가 바뀐 경우에만 교체, 매 프레임 Niagara 재시작 방지
		ActiveEffect->DeactivateImmediate();
		ActiveEffect->SetAsset(DesiredSystem);
	}
	if ((bSystemChanged || !ActiveEffect->IsActive()) && IsValid(Player->GetMesh())
		&& UNiagaraFunctionLibrary::GetSkeletalMeshDataInterface(ActiveEffect, TEXT("User.CharacterMesh")))
	{
		// 최초 활성화·강화 시스템 교체 시 3인칭 전신 메시 재연결
		UNiagaraFunctionLibrary::OverrideSystemUserVariableSkeletalMeshComponent(ActiveEffect, TEXT("User.CharacterMesh"), Player->GetMesh());
	}

	FVector Velocity = Player->GetVelocity();
	Velocity.Z = 0.0;
	const float Speed = Velocity.ContainsNaN() ? 0.0f : static_cast<float>(Velocity.Size());
	const float SpawnScale = FMath::Clamp((Speed - Settings.MinimumSpeed) / (Settings.FullSpeed - Settings.MinimumSpeed), 0.0f, 1.0f);
	if (Speed > Settings.MinimumSpeed && !Velocity.IsNearlyZero())
	{
		TravelRotation = Velocity.Rotation().Quaternion();
	}
	const FVector TravelDirection = Velocity.ContainsNaN() || Velocity.IsNearlyZero()
		? TravelRotation.GetForwardVector() : Velocity.GetSafeNormal();

	// 시선만 돌려도 이미 남은 궤적이 함께 회전하지 않도록 이동 방향 유지
	ActiveEffect->SetWorldLocationAndRotation(
		Player->GetActorLocation() + TravelRotation.RotateVector(Settings.Attachment.LocationOffset),
		TravelRotation * Settings.Attachment.RotationOffset.Quaternion());
	ActiveEffect->SetVariableFloat(SpeedParameter, Speed);
	ActiveEffect->SetVariableFloat(SpawnRateParameter, SpawnScale);
	ActiveEffect->SetVariableFloat(FadeParameter, 1.0f);
	ActiveEffect->SetVariableVec3(TravelDirectionParameter, TravelDirection);
	if (bSystemChanged)
	{
		ActiveEffect->Activate(true);
	}
}

void UTBAttackMovementTrailComponent::StopEmission()
{
	if (!bEmitting)
	{
		return;
	}

	bEmitting = false;
	SourceASC.Reset();
	SourcePlayer.Reset();
	FadeElapsed = 0.0f;
	if (!IsValid(ActiveEffect) || Settings.Attachment.TrailFadeOutDuration <= 0.0f)
	{
		DestroyComponent();
		return;
	}

	// 해제·사망·취소 후 새 방출과 색 변경 중단, 남은 입자만 짧게 소멸
	ActiveEffect->SetVariableFloat(SpawnRateParameter, 0.0f);
	ActiveEffect->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	ActiveEffect->Deactivate();
}

void UTBAttackMovementTrailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}
	if (!IsValid(ActiveEffect))
	{
		DestroyComponent();
		return;
	}

	if (bEmitting)
	{
		const ATBPlayer* Player = SourcePlayer.Get();
		if (IsValid(Player) && !Player->IsDead())
		{
			UpdateTrail();
			return;
		}
		StopEmission();
		if (!IsValid(ActiveEffect))
		{
			return;
		}
	}

	FadeElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(FadeElapsed / FMath::Max(Settings.Attachment.TrailFadeOutDuration, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
	ActiveEffect->SetVariableFloat(FadeParameter, 1.0f - FMath::SmoothStep(0.0f, 1.0f, Alpha));
	if (Alpha >= 1.0f)
	{
		DestroyComponent();
	}
}

void UTBAttackMovementTrailComponent::ClearTrail()
{
	bEmitting = false;
	SourcePlayer.Reset();
	SourceASC.Reset();
	SetComponentTickEnabled(false);
	if (IsValid(ActiveEffect))
	{
		ActiveEffect->DestroyComponent();
	}
	ActiveEffect = nullptr;
}

void UTBAttackMovementTrailComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	ClearTrail();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UTBAttackMovementTrailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearTrail();
	Super::EndPlay(EndPlayReason);
}
