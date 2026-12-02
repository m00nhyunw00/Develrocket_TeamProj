#include "UI/HUD/TBHitMarkerWidget.h"
#include "Character/Player/TBPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/Image.h"

void UTBHitMarkerWidget::SetShowHitMarker(bool bIsKill)
{
	if (!HitMarker || !HitMarkerAnim)
	{
		return;
	}
	
	// 처치면 KillColor, 아니면 HitColor
	HitMarker->SetColorAndOpacity(bIsKill ? KillColor : HitColor);
	
	// 재생 중이어도 처음부터 다시
	PlayAnimation(HitMarkerAnim, 0.f, 1);

	// 명중 피드백 소리를 끈 캐릭터(아마나이)는 표시만 하고 소리는 생략
	const ATBPlayer* Player = Cast<ATBPlayer>(GetOwningPlayerPawn());
	if (!Player || Player->ShouldPlayHitFeedbackSounds())
	{
		UGameplayStatics::PlaySound2D(this, bIsKill ? KillSound : HitSound);
	}
}
