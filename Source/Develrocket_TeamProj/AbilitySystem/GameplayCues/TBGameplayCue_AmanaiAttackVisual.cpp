#include "AbilitySystem/GameplayCues/TBGameplayCue_AmanaiAttackVisual.h"

#include "TBGameplayTags.h"

UTBGameplayCue_AmanaiAttackVisual::UTBGameplayCue_AmanaiAttackVisual()
{
	FTBAttackVisualSettings HeavyAttack;
	HeavyAttack.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_HeavyAttack;
	FTBAttackTrailSegment RightBlade;
	RightBlade.StartSocket = TEXT("FX_WeaponBase_R");
	RightBlade.EndSocket = TEXT("FX_WeaponTip_R");
	HeavyAttack.TrailSegments.Add(RightBlade);

	FTBAttackTrailSegment LeftBlade;
	LeftBlade.StartSocket = TEXT("FX_WeaponBase_L");
	LeftBlade.EndSocket = TEXT("FX_WeaponTip_L");
	HeavyAttack.TrailSegments.Add(LeftBlade);
	HeavyAttack.TrailFadeOutDuration = 0.2f;
	AmanaiAttackVisuals.Add(HeavyAttack);

	FTBAttackVisualSettings SwordWave = HeavyAttack;
	SwordWave.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_SwordWave;
	AmanaiAttackVisuals.Add(SwordWave);

	FTBAttackVisualSettings Guard = HeavyAttack;
	Guard.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_Guard;
	AmanaiAttackVisuals.Add(Guard);

	FTBAttackVisualSettings Dash;
	Dash.CueTag = TBGameplayTags::GameplayCue_Amanai_Attack_Dash;
	Dash.bAttachToCharacterRoot = true;
	Dash.EffectDuration = 0.25f;
	Dash.TrailFadeOutDuration = 0.3f;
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
	OutSettings.bAttachToCharacterRoot = bDash;
	if (bDash)
	{
		// 카메라나 검 소켓과 무관한 캐릭터 이동 경로 사용
		OutSettings.SocketName = NAME_None;
		OutSettings.TrailEndSocketName = NAME_None;
		OutSettings.TrailSegments.Reset();
		if (FMath::IsFinite(Parameters.RawMagnitude) && Parameters.RawMagnitude > 0.0f)
		{
			OutSettings.EffectDuration = Parameters.RawMagnitude;
		}
	}

	return true;
}
