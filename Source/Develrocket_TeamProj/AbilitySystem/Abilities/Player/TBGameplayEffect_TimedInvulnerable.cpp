#include "AbilitySystem/Abilities/Player/TBGameplayEffect_TimedInvulnerable.h"

#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "TBGameplayTags.h"

UTBGameplayEffect_TimedInvulnerable::UTBGameplayEffect_TimedInvulnerable()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;

	FSetByCallerFloat Duration;
	Duration.DataTag = TBGameplayTags::Data_Duration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(Duration);

	auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("InvulnerableTags"));
	GEComponents.Add(TargetTags);
	FInheritedTagContainer Tags;
	// 하위 태그라 State.Invulnerable 검사(피해·타겟팅)에도 걸리고, HUD는 이 태그만 보고 몽타주 무적과 구분
	Tags.AddTag(TBGameplayTags::State_Invulnerable_Timed);
	TargetTags->SetAndApplyTargetTagChanges(Tags);

	// GE가 유지되는 동안 큐 활성 → 만료 시 엔진이 OnRemove 호출, 서버 적용만으로 모든 클라에 표시
	GameplayCues.Add(FGameplayEffectCue(TBGameplayTags::GameplayCue_Player_Invulnerable, 0.0f, 1.0f));
}
