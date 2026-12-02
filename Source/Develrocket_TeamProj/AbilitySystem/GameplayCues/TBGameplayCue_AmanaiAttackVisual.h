#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_AttackVisual.h"
#include "TBGameplayCue_AmanaiAttackVisual.generated.h"

// 공통 재생 기능을 사용하는 아마나이 강공격·참격·회오리·돌진 연출
UCLASS(Blueprintable, HideCategories = (AttackVisuals))
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_AmanaiAttackVisual : public UTBGameplayCue_AttackVisual
{
	GENERATED_BODY()

public:
	// F·E·회오리·돌진 전용 연출 설정 초기화
	UTBGameplayCue_AmanaiAttackVisual();

protected:
	// 기본 공격을 제외한 공격 태그별 연출 목록
	UPROPERTY(EditDefaultsOnly, Category = "AmanaiAttackVisuals", meta = (TitleProperty = "CueTag"))
	TArray<FTBAttackVisualSettings> AmanaiAttackVisuals;

	// 질풍참 잔상을 자기 1인칭 카메라 전방으로 이동할 거리
	UPROPERTY(EditDefaultsOnly, Category = "AmanaiAttackVisuals|Dash", meta = (ClampMin = "0.0", Units = "cm"))
	float DashFirstPersonForwardOffset = 100.0f;

	// 양손 검 트레일과 실제 돌진 시간에 맞춘 몸 잔상 선택
	virtual bool ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const override;
};
