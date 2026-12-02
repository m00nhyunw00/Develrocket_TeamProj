#include "Combat/TBHeadshotSettings.h"

#include "Character/Player/TBPlayer.h"
#include "Engine/HitResult.h"

float TBHeadshot::CalculateDamage(float BaseDamage, const FHitResult& HitResult, const FTBHeadshotSettings& Settings)
{
	if (!Settings.bCanHeadshot || !FMath::IsFinite(BaseDamage) || BaseDamage <= 0.0f
		|| !FMath::IsFinite(Settings.HeadshotMultiplier) || Settings.HeadshotMultiplier < 1.0f)
	{
		return BaseDamage;
	}

	const ATBPlayer* Target = Cast<ATBPlayer>(HitResult.GetActor());
	if (!IsValid(Target) || !Target->IsHeadshotHit(HitResult))
	{
		return BaseDamage;
	}

	// 비정상 배율로 인한 오버플로 시 기존 피해량 유지
	const float HeadshotDamage = BaseDamage * Settings.HeadshotMultiplier;
	return FMath::IsFinite(HeadshotDamage) ? HeadshotDamage : BaseDamage;
}
