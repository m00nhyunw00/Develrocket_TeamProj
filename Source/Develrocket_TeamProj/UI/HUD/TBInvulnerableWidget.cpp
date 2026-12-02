#include "UI/HUD/TBInvulnerableWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTBInvulnerableWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 무적이 아닐 때는 숨긴 상태로 시작
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBInvulnerableWidget::SetRemaining(float Remaining, float Duration)
{
	const bool bVisible = Remaining > 0.0f && Duration > 0.0f;
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bVisible)
	{
		return;
	}

	// 5초든 2초든 항상 1 → 0 비율로 넘겨서 머티리얼은 실제 시간을 몰라도 됨
	const float Ratio = FMath::Clamp(Remaining / Duration, 0.0f, 1.0f);

	// 첫 호출 때 Brush의 머티리얼로 동적 인스턴스를 만들고, 이후엔 같은 인스턴스 재사용
	if (IconImage)
	{
		if (UMaterialInstanceDynamic* MID = IconImage->GetDynamicMaterial())
		{
			MID->SetScalarParameterValue(RemainingParameterName, Ratio);
		}
	}

	if (RemainingText)
	{
		FNumberFormattingOptions Format;
		Format.MinimumFractionalDigits = 1;
		Format.MaximumFractionalDigits = 1;
		RemainingText->SetText(FText::AsNumber(Remaining, &Format));
	}
}
