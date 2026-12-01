#include "UI/HUD/TBAmanaiCrosshairWidget.h"

#include "Animation/WidgetAnimation.h"

bool UTBAmanaiCrosshairWidget::OnAttackHit(uint8 HitIndex, bool bKilled)
{
	UWidgetAnimation* HitAnim = nullptr;
	switch (HitIndex)
	{
	case 1: HitAnim = Stroke1_HitAnim; break;
	case 2: HitAnim = Stroke2_HitAnim; break;
	default: break;
	}

	// 타 구분이 없는 명중(월아천충 등)은 공통 HitMarker에 맡김
	if (!HitAnim)
	{
		return false;
	}

	// 재생 중이어도 처음부터 다시
	PlayAnimation(HitAnim, 0.0f, 1);
	return true;
}
