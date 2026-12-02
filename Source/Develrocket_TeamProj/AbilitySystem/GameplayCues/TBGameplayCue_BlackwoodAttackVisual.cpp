#include "AbilitySystem/GameplayCues/TBGameplayCue_BlackwoodAttackVisual.h"

#include "NiagaraSystem.h"

bool FTBBlackwoodAttackVisualSettings::Serialize(FArchive& Ar)
{
	return FTBAttackVisualSettings::Serialize(Ar);
}

void FTBBlackwoodAttackVisualSettings::PostSerialize(const FArchive& Ar)
{
	if (ShouldMigrateLegacySettings(Ar))
	{
		Enhanced.AttachedSystem = EnhancedSystem_DEPRECATED;
		Enhanced.TrailSystem = EnhancedTrailSystem_DEPRECATED;
		Enhanced.MuzzleImpactSystem = EnhancedMuzzleImpactSystem_DEPRECATED;
	}
	FTBAttackVisualSettings::PostSerialize(Ar);
}

bool UTBGameplayCue_BlackwoodAttackVisual::ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const
{
	const FTBBlackwoodAttackVisualSettings* Settings = BlackwoodAttackVisuals.FindByPredicate(
		[&Parameters](const FTBBlackwoodAttackVisualSettings& Candidate)
		{
			return Candidate.CueTag.IsValid() && Candidate.CueTag == Parameters.OriginalTag;
		});
	if (!Settings)
	{
		return false;
	}

	// 저장된 설정을 변경하지 않고 이번 실행에 사용할 일반 슬롯만 선택
	OutSettings = static_cast<const FTBAttackVisualSettings&>(*Settings);
	if (OutSettings.VisualType == ETBAttackVisualType::MovementTrail)
	{
		// 달리기 도중의 강화 On·Off는 대상 ASC의 복제 태그로 계속 반영
		OutSettings.MovementTrail.EnhancedSystem = Settings->Enhanced.AttachedSystem;
		return true;
	}
	if (Parameters.NormalizedMagnitude > 0.5f)
	{
		if (FTBAttackAttachedVisualSettings* Attachment = OutSettings.GetAttachmentSettings())
		{
			Attachment->NormalSystem = Settings->Enhanced.AttachedSystem;
		}
		if (IsValid(Settings->Enhanced.TrailSystem.Get()))
		{
			OutSettings.Firearm.TrailSystem = Settings->Enhanced.TrailSystem;
		}
		if (IsValid(Settings->Enhanced.MuzzleImpactSystem.Get()))
		{
			OutSettings.Firearm.MuzzleImpactSystem = Settings->Enhanced.MuzzleImpactSystem;
		}
	}

	return true;
}
