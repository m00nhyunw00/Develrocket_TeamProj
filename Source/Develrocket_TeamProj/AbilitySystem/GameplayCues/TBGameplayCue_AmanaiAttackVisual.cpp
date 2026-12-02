#include "AbilitySystem/GameplayCues/TBGameplayCue_AmanaiAttackVisual.h"

#include "TBGameplayTags.h"

UTBGameplayCue_AmanaiAttackVisual::UTBGameplayCue_AmanaiAttackVisual()
{
	FTBAttackVisualSettings HeavyAttack;
	HeavyAttack.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_HeavyAttack;
	HeavyAttack.VisualType = ETBAttackVisualType::BladeTrail;
	FTBAttackTrailSegment RightBlade;
	RightBlade.StartSocket = TEXT("FX_WeaponBase_R");
	RightBlade.EndSocket = TEXT("FX_WeaponTip_R");
	HeavyAttack.BladeTrail.TrailSegments.Add(RightBlade);

	FTBAttackTrailSegment LeftBlade;
	LeftBlade.StartSocket = TEXT("FX_WeaponBase_L");
	LeftBlade.EndSocket = TEXT("FX_WeaponTip_L");
	HeavyAttack.BladeTrail.TrailSegments.Add(LeftBlade);
	HeavyAttack.BladeTrail.Attachment.TrailFadeOutDuration = 0.2f;
	AmanaiAttackVisuals.Add(HeavyAttack);

	FTBAttackVisualSettings SwordWave = HeavyAttack;
	SwordWave.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_SwordWave;
	AmanaiAttackVisuals.Add(SwordWave);

	FTBAttackVisualSettings Guard = HeavyAttack;
	Guard.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_Guard;
	AmanaiAttackVisuals.Add(Guard);

	FTBAttackVisualSettings Dash;
	Dash.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_Dash;
	Dash.VisualType = ETBAttackVisualType::BodyAfterimage;
	Dash.EffectDuration = 0.25f;
	AmanaiAttackVisuals.Add(Dash);
}

bool UTBGameplayCue_AmanaiAttackVisual::ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const
{
	const bool bDash = Parameters.OriginalTag == TBGameplayTags::GameplayCue_Amanai_Attack_Dash;
	if (!bDash && Parameters.OriginalTag != TBGameplayTags::GameplayCue_Amanai_Attack_HeavyAttack
		&& Parameters.OriginalTag != TBGameplayTags::GameplayCue_Amanai_Attack_SwordWave
		&& Parameters.OriginalTag != TBGameplayTags::GameplayCue_Amanai_Attack_Guard)
	{
		return false;
	}

	const FTBAttackVisualSettings* Settings = AmanaiAttackVisuals.FindByPredicate(
		[&Parameters](const FTBAttackVisualSettings& Candidate)
		{
			return Candidate.CueTag == Parameters.OriginalTag;
		});
	if (!Settings)
	{
		return false;
	}

	OutSettings = *Settings;
	OutSettings.VisualType = bDash ? ETBAttackVisualType::BodyAfterimage : ETBAttackVisualType::BladeTrail;
	if (bDash)
	{
		// 저장된 연출 배열과 독립적인 질풍참 전용 1인칭 위치 보정
		OutSettings.BodyAfterimage.FirstPersonForwardOffset = DashFirstPersonForwardOffset;

		// 몸 잔상 방출 시간을 실제 돌진 구간에 맞춤
		if (FMath::IsFinite(Parameters.RawMagnitude) && Parameters.RawMagnitude > 0.0f)
		{
			OutSettings.EffectDuration = Parameters.RawMagnitude;
		}
	}
	else
	{
		// F·E·회오리는 시점별 검 메시의 소켓 사용
		OutSettings.BladeTrail.Attachment.bAttachToCharacterRoot = false;
	}

	return true;
}
