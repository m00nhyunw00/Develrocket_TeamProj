#include "UI/Interact/TBInteractPromptWIdget.h"

#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/TextBlock.h"
#include "Animation/WidgetAnimation.h"

void UTBInteractPromptWidget::ShowPrompt(const FText& Key, const FText& Prompt)
{
	if (!InputText || !ActText)
	{
		return;
	}
	
	ActText->SetText(Prompt);
	InputText->SetText(Key);

	// 대상이 바뀌어 다시 호출될 때가 아니라 숨김→표시 순간에만 재생
	if (GetVisibility() != ESlateVisibility::HitTestInvisible)
	{
		UGameplayStatics::PlaySound2D(this, ShowSound);
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	
	if (Anim_Open)
	{
		PlayAnimation(Anim_Open);
	}
	
}

void UTBInteractPromptWidget::HidePrompt()
{
	SetVisibility(ESlateVisibility::Collapsed);
}
