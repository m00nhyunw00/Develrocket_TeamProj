#include "Character/Player/TBPlayer.h"

#include "Camera/PlayerCameraManager.h"
#include "Character/Monster/TBMonster.h"
#include "Components/TBOutlineComponent.h"
#include "Components/TBPoolStateComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/TBBloodPulseCameraModifier.h"

namespace
{
	constexpr double PulseEndHoldSeconds = 0.05;
	constexpr double CombatOutlineSeconds = 5.0;
	const FName PulseOriginParameter(TEXT("PulseOrigin"));
	const FName PulseRadiusParameter(TEXT("PulseRadius"));
	const FName PulseOpacityParameter(TEXT("PulseOpacity"));

	double GetBloodPulseServerTime(const UWorld& World)
	{
		const AGameStateBase* GameState = World.GetGameState();
		return GameState ? GameState->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
	}

	bool EnsureOutlineCamera(ATBPlayer& Player)
	{
		const APlayerController* Controller = Player.GetController<APlayerController>();
		APlayerCameraManager* CameraManager = Controller && Controller->GetLocalPlayer() ? Controller->PlayerCameraManager.Get() : nullptr;
		return IsValid(CameraManager)
			&& (CameraManager->FindCameraModifierByClass(UTBBloodPulseCameraModifier::StaticClass())
				|| CameraManager->AddNewCameraModifier(UTBBloodPulseCameraModifier::StaticClass()));
	}
}

// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다
// 이거 Q 플레이어캐릭터들의 스킬인데 여기있는거 쫌 에바임 나중에 Pulse어빌리티쪽으로 빼야겠다

void ATBPlayer::ClientStartBloodPulse_Implementation(FVector_NetQuantize Origin, float MaxRadius, float ExpansionSeconds,
	double ServerStart)
{
	if (!IsLocallyControlled() || IsDead() || !GetWorld() || !BloodPulseMaterial || !EnsureOutlineCamera(*this)) return;

	const double Elapsed = FMath::Max(0.0, GetBloodPulseServerTime(*GetWorld()) - ServerStart);
	if (Elapsed >= ExpansionSeconds) return;

	if (!BloodPulseMaterialInstance)
	{
		BloodPulseMaterialInstance = UMaterialInstanceDynamic::Create(BloodPulseMaterial, this);
	}
	if (!BloodPulseMaterialInstance) return;

	BloodPulseMaxRadius = MaxRadius;
	BloodPulseExpansionSeconds = ExpansionSeconds;
	BloodPulseServerStart = ServerStart;
	bBloodPulseReachedMaxRadius = false;
	BloodPulseMaterialInstance->SetVectorParameterValue(PulseOriginParameter, FLinearColor(Origin.X, Origin.Y, Origin.Z));
	UpdateBloodPulseVisual();
}

void ATBPlayer::ClientRevealBloodPulseHits_Implementation(const TArray<FTBBloodPulseHit>& Hits)
{
	if (!IsLocallyControlled() || IsDead() || !GetWorld() || !EnsureOutlineCamera(*this)) return;

	const double Now = GetBloodPulseServerTime(*GetWorld());
	for (const FTBBloodPulseHit& Hit : Hits)
	{
		AActor* Target = Hit.Target.Get();
		if (!IsValid(Target) || Target == this || Target->IsHidden() || Hit.ServerExpiration <= Now) continue;

		const UTBPoolStateComponent* Pool = Target->FindComponentByClass<UTBPoolStateComponent>();
		if (Pool ? !Pool->IsPoolActive() || Hit.PoolGeneration != Pool->GetPoolGeneration() : Hit.PoolGeneration >= 0)
		{
			continue;
		}
		if (UTBOutlineComponent* Outline = Target->FindComponentByClass<UTBOutlineComponent>())
		{
			Outline->RevealWithBloodPulse(this, Hit.ServerExpiration - Now);
		}
	}
}

void ATBPlayer::NotifyCombatOutlineTarget(ATBCharacterBase* Target)
{
	if (!HasAuthority() || IsDead() || !GetWorld() || !IsValid(Target) || Target == this) return;

	const ATBPlayer* Player = Cast<ATBPlayer>(Target);
	const ATBMonster* Monster = Cast<ATBMonster>(Target);
	if ((!Player && !Monster) || (Player && Player->IsDead()) || (Monster && Monster->IsDead())) return;

	const UTBPoolStateComponent* Pool = Target->FindComponentByClass<UTBPoolStateComponent>();
	if (Pool && !Pool->IsPoolActive()) return;
	ClientRevealCombatTarget(Target, GetBloodPulseServerTime(*GetWorld()) + CombatOutlineSeconds,
		Pool ? static_cast<int64>(Pool->GetPoolGeneration()) : -1);
}

void ATBPlayer::ClientRevealCombatTarget_Implementation(ATBCharacterBase* Target, double ServerExpiration, int64 PoolGeneration)
{
	if (!IsLocallyControlled() || IsDead() || !GetWorld() || !IsValid(Target) || Target == this || Target->IsHidden()) return;

	const double Remaining = ServerExpiration - GetBloodPulseServerTime(*GetWorld());
	if (Remaining <= 0.0) return;

	const UTBPoolStateComponent* Pool = Target->FindComponentByClass<UTBPoolStateComponent>();
	if (Pool ? !Pool->IsPoolActive() || PoolGeneration != Pool->GetPoolGeneration() : PoolGeneration >= 0) return;

	if (UTBOutlineComponent* Outline = Target->FindComponentByClass<UTBOutlineComponent>(); Outline && EnsureOutlineCamera(*this))
	{
		Outline->RevealInCombat(this, Remaining);
	}
}

void ATBPlayer::UpdateBloodPulseVisual()
{
	if (BloodPulseExpansionSeconds <= 0.0f) return;

	const double Elapsed = GetBloodPulseServerTime(*GetWorld()) - BloodPulseServerStart;
	if (IsDead() || (bBloodPulseReachedMaxRadius && Elapsed >= BloodPulseExpansionSeconds + PulseEndHoldSeconds))
	{
		BloodPulseExpansionSeconds = 0.0f;
		return;
	}

	const double Alpha = FMath::Clamp(Elapsed / BloodPulseExpansionSeconds, 0.0, 1.0);
	bBloodPulseReachedMaxRadius |= Alpha >= 1.0;
	BloodPulseMaterialInstance->SetScalarParameterValue(PulseRadiusParameter, BloodPulseMaxRadius * Alpha);
	BloodPulseMaterialInstance->SetScalarParameterValue(PulseOpacityParameter, FMath::Lerp(1.0, 0.25, Alpha));
}
