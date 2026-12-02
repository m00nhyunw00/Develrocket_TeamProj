#include "UI/HUD/TBAmmoWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"

void UTBAmmoWidget::SetPowerGaugeRatio(float Ratio)
{
	if (PowerIcon)
	{
		// 투명 여백을 제외한 아이콘 영역 기준으로 채움 (0이면 완전히 비움)
		PowerIcon->SetPercent(Ratio > 0.0f ? FMath::Lerp(PowerFillStart, PowerFillEnd, FMath::Clamp(Ratio, 0.0f, 1.0f)) : 0.0f);
	}

	const bool bFull = Ratio >= 1.0f - KINDA_SMALL_NUMBER;
	if (bFull && !bPowerGaugeFull)
	{
		UGameplayStatics::PlaySound2D(this, PowerGaugeFullSound);
	}
	bPowerGaugeFull = bFull;
}

void UTBAmmoWidget::SetAmmo(int32 CurrentAmmo, int32 AmmoAtLastReload, int32 MagazineSize, bool bCanReload)
{
	if (bInfiniteAmmo)
	{
		if (ReloadText)
		{
			ReloadText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	if (AmmoText)
	{
		const FString AmmoString = FString::Printf(TEXT("%d / %d"), CurrentAmmo, AmmoAtLastReload);

		AmmoText->SetText(FText::FromString(AmmoString));

		// 탄약 부족 색상은 탄창 최대 용량 기준
		const bool bLowAmmo = MagazineSize > 0 && static_cast<float>(CurrentAmmo) / MagazineSize <= LowAmmoRatio;

		AmmoText->SetColorAndOpacity(bLowAmmo ? AmmoLowColor : AmmoNormalColor);
	}

	if (ReloadText)
	{
		ReloadText->SetText(FText::FromString(bCanReload ? TEXT("RELOAD") : TEXT("NO AMMO")));

		ReloadText->SetVisibility(CurrentAmmo <= 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
