#include "UI/HUD/TBHealthBarWidget.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UTBHealthBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetPowerVisible(false);                          // 로비에서는 숨김, 전장에서 ShowPowerPanel이 켬
	HideSunBurn();                                   // 불은 태양빛 피해를 받을 때만 표시
}

void UTBHealthBarWidget::NativeDestruct()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SunBurnTimer);
	}
	Super::NativeDestruct();
}

void UTBHealthBarWidget::RefreshSunBurn()
{
	if (!SunBurnEffect)
	{
		return;
	}

	SunBurnEffect->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 같은 핸들로 다시 SetTimer하면 남은 시간이 처음부터 다시 시작됨 → 피해가 이어지는 동안 계속 켜짐
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SunBurnTimer, this, &ThisClass::HideSunBurn, SunBurnHoldTime, false);
	}
}

void UTBHealthBarWidget::HideSunBurn()
{
	if (SunBurnEffect)
	{
		SunBurnEffect->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UTBHealthBarWidget::SetPowerVisible(bool bVisible)
{
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (PowerOutline)
	{
		PowerOutline->SetVisibility(NewVisibility);
	}
}

void UTBHealthBarWidget::SetPowerGaugeRatio(float Ratio)
{
	// 체력과 같은 방식으로 투명 여백 보정
	if (PowerOutline)
	{
		PowerOutline->SetPercent(Ratio > 0.0f ? FMath::Lerp(PowerFillStart, PowerFillEnd, Ratio) : 0.0f);
	}
}

void UTBHealthBarWidget::SetHealth(float CurrentHealth, float MaxHealth)
{
	// 최대 체력이 바뀔 때만 눈금 재생성 
	if (!FMath::IsNearlyEqual(MaxHealth,CachedMaxHealth))
	{
		CachedMaxHealth = MaxHealth;
		RebuildTicks(MaxHealth);
	}

	// "현재 / 최대" 숫자: 0.3처럼 살아 있는 체력이 0으로 보이지 않게 현재값은 올림
	if (HealthText)
	{
		HealthText->SetText(FText::Format(
			NSLOCTEXT("TBHealthHUD", "HealthValue", "{0} / {1}"),
			FText::AsNumber(FMath::CeilToInt(FMath::Max(CurrentHealth, 0.0f))),
			FText::AsNumber(FMath::RoundToInt(MaxHealth))));
	}

	if (!HealthBar)
	{
		return;
	}

	// 실제 체력 비율
	const float HealthRatio = MaxHealth > 0.0f
		? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f)
		: 0.0f;

	if (HealthRatio <= 0.0f)
	{
		HealthBar->SetPercent(0.0f);
		return;
	}

	// 투명 여백을 제외한 빨간 영역 기준으로 표시값 보정
	const float DisplayPercent =
		FMath::Lerp(FillStart, FillEnd, HealthRatio);

	HealthBar->SetPercent(DisplayPercent);
}

void UTBHealthBarWidget::RebuildTicks(float MaxHealth)
{
	if (!TickLayer)
	{
		return;
	}
	
	TickLayer->ClearChildren();
	
	// 간격이 0 이하면 무한 루프가 되므로 반드시 막음
	if (!TickTexture || TickInterval <= 0.0f || MaxHealth <= 0.0f)
	{
		return;
	}
	
	// float 누적 오차를 피하려고 정수 인덱스로 반복
	for (int32 Index = 1; ; ++Index)
	{
		const float TickHealth = TickInterval * Index;
		
		// 끝(최대 체력) 위치에는 눈금 불필요
		if (TickHealth >= MaxHealth - KINDA_SMALL_NUMBER)
		{
			break;
		}

		UImage* Tick = WidgetTree->ConstructWidget<UImage>();
		Tick->SetBrushFromTexture(TickTexture);

		// 위치·크기는 Image가 아니라 부모에 붙을 때 생기는 Slot이 가진다
		UCanvasPanelSlot* TickSlot = TickLayer->AddChildToCanvas(Tick);
		if (!TickSlot)
		{
			continue;
		}

		// 채움과 같은 Lerp를 써야 체력 끝과 눈금이 정확히 겹침
		const float X = FMath::Lerp(FillStart, FillEnd, TickHealth / MaxHealth);

		// 앵커를 비율로 주고 Offset 0 → 바 크기가 바뀌어도 같이 늘고 줄어듦
		TickSlot->SetAnchors(FAnchors(X - TickHalfWidth, TickTop, X + TickHalfWidth, TickBottom));
		TickSlot->SetOffsets(FMargin(0.0f));
	}
}
