#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/HUD/TBHitReactiveCrosshair.h"
#include "TBAmanaiCrosshairWidget.generated.h"

class UImage;
class UWidgetAnimation;

// 아마나이 X자 조준선, 기본 공격 1·2타 명중 시 해당 획만, 그 외 명중 시 두 획 모두 붉게 표시
// 위젯 배치: 흰 획(Stroke1_Base, Stroke2_Base) 위에 붉은 획(Stroke1_Hit, Stroke2_Hit)
// 붉은 획이 항상 위 레이어라 교차 부분도 흰색이 붉은색을 덮지 않음
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBAmanaiCrosshairWidget : public UUserWidget, public ITBHitReactiveCrosshair
{
	GENERATED_BODY()

public:
	// 1타: 왼쪽 아래 → 오른쪽 위 획, 2타: 오른쪽 아래 → 왼쪽 위 획, 0(월아천충·질풍참 등): 두 획 모두
	virtual bool OnAttackHit(uint8 HitIndex, bool bKilled) override;

protected:
	// 평소 투명(Color and Opacity 알파 0)인 붉은 획
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Stroke1_Hit;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Stroke2_Hit;

	// 붉은 획 알파 0 → 1 → 0 연출 (WBP에서 만들기 전까지 없어도 컴파일되도록 Optional)
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Stroke1_HitAnim;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Stroke2_HitAnim;
};
