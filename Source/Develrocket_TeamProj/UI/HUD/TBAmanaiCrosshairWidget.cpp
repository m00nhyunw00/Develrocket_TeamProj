#include "UI/HUD/TBAmanaiCrosshairWidget.h"

#include "Animation/WidgetAnimation.h"

bool UTBAmanaiCrosshairWidget::OnAttackHit(uint8 HitIndex, bool bKilled)
{
	// 기본 공격 1·2타는 해당 획만, 타 구분이 없는 명중(월아천충·질풍참 등)은 두 획 모두
	const bool bStroke1 = HitIndex == 1 || HitIndex == 0;
	const bool bStroke2 = HitIndex == 2 || HitIndex == 0;

	// 재생 중이어도 처음부터 다시
	bool bPlayed = false;
	if (bStroke1 && Stroke1_HitAnim)
	{
		PlayAnimation(Stroke1_HitAnim, 0.0f, 1);
		bPlayed = true;
	}
	if (bStroke2 && Stroke2_HitAnim)
	{
		PlayAnimation(Stroke2_HitAnim, 0.0f, 1);
		bPlayed = true;
	}

	// 애니메이션이 없거나 알 수 없는 번호면 공통 HitMarker에 맡김
	return bPlayed;
}
