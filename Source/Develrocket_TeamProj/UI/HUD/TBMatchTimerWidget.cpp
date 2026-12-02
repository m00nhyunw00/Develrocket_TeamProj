#include "UI/HUD/TBMatchTimerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/DaySystemComponent.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Framework/TBLevelManager.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 숫자가 커졌다 돌아오는 시간 / 다음 숫자 직전에 사라지기 시작하는 시점 (초 단위 비율)
	constexpr float CountdownPopDuration = 0.35f;
	constexpr float CountdownFadeStart = 0.7f;
	constexpr float DayNightDialSize = 192.0f;
}

UTBMatchTimerWidget::UTBMatchTimerWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static const ConstructorHelpers::FObjectFinder<UFont> Font(
		TEXT("/Game/_Game/Blueprints/UI/Fonts/Cinzel-Bold_Font.Cinzel-Bold_Font"));
	TimerFont = Font.Object;
	static const ConstructorHelpers::FObjectFinder<UTexture2D> Dial(
		TEXT("/Game/_Game/UI/DayNight/T_DayNight_Dial.T_DayNight_Dial"));
	static const ConstructorHelpers::FObjectFinder<UTexture2D> Frame(
		TEXT("/Game/_Game/UI/DayNight/T_DayNight_Frame.T_DayNight_Frame"));
	DayNightDialTexture = Dial.Object;
	DayNightFrameTexture = Frame.Object;
}

TSharedRef<SWidget> UTBMatchTimerWidget::RebuildWidget()
{
	// WBP에서 직접 배치한 경우(루트가 있음)는 그대로 사용, 순수 C++ 생성이면 기본 배치를 만듦
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

void UTBMatchTimerWidget::BuildDefaultLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	auto MakeText = [this, Root](FName Name, int32 FontSize, const FAnchors& Anchors, const FVector2D& Offset)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->SetFont(TimerFont ? FSlateFontInfo(TimerFont, FontSize) : FCoreStyle::GetDefaultFontStyle("Bold", FontSize));
		Text->SetJustification(ETextJustify::Center);
		Text->SetShadowOffset(FVector2D(2.0f, 2.0f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));
		Text->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

		UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Text);
		CanvasSlot->SetAnchors(Anchors);
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CanvasSlot->SetPosition(Offset);
		CanvasSlot->SetAutoSize(true);
		return Text;
	};

	// 상단 중앙 시계, 화면 중앙보다 약간 위의 카운트다운 (조준점을 가리지 않게)
	TimerText = MakeText(TEXT("TimerText"), 30, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 48.0f));
	CountdownText = MakeText(TEXT("CountdownText"), 110, FAnchors(0.5f, 0.38f), FVector2D::ZeroVector);
	CountdownText->SetVisibility(ESlateVisibility::Collapsed);
	BuildDayNightDial(Root);
}

void UTBMatchTimerWidget::BuildDayNightDial(UCanvasPanel* Root)
{
	if (!DayNightDialTexture || !DayNightFrameTexture) return;

	DayNightClip = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DayNightClip"));
	DayNightClip->SetClipping(EWidgetClipping::ClipToBoundsAlways);
	DayNightClip->SetVisibility(ESlateVisibility::Collapsed);

	const float Radius = DayNightDialSize * 0.5f;
	UCanvasPanelSlot* ClipSlot = Root->AddChildToCanvas(DayNightClip);
	ClipSlot->SetAnchors(FAnchors(0.5f, 0.0f));
	ClipSlot->SetAlignment(FVector2D(0.5f, 0.0f));
	ClipSlot->SetSize(FVector2D(DayNightDialSize, Radius));

	auto AddLayer = [this, Radius](FName Name, UTexture2D* Texture, int32 ZOrder)
	{
		UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
		Image->SetBrushFromTexture(Texture);
		Image->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		UCanvasPanelSlot* LayerSlot = DayNightClip->AddChildToCanvas(Image);
		LayerSlot->SetPosition(FVector2D(0.0f, -Radius));
		LayerSlot->SetSize(FVector2D(DayNightDialSize, DayNightDialSize));
		LayerSlot->SetZOrder(ZOrder);
		return Image;
	};

	DayNightDial = AddLayer(TEXT("DayNightDial"), DayNightDialTexture, 0);
	AddLayer(TEXT("DayNightFrame"), DayNightFrameTexture, 1);
}

ATBLevelManager* UTBMatchTimerWidget::ResolveLevelManager()
{
	if (ATBLevelManager* Manager = CachedLevelManager.Get())
	{
		return Manager;
	}

	// 클라는 입장 직후 LevelManager가 아직 복제되지 않았을 수 있어 1초마다 다시 찾음
	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < NextLevelManagerSearchTime)
	{
		return nullptr;
	}
	NextLevelManagerSearchTime = World->GetTimeSeconds() + 1.0f;
	CachedLevelManager = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
	return CachedLevelManager.Get();
}

void UTBMatchTimerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const ATBLevelManager* Manager = ResolveLevelManager();
	const bool bShowTimer = Manager && Manager->IsMatchStarted();
	if (DayNightClip)
	{
		float Angle = 0.0f;
		const bool bShowDial = bShowTimer && Manager->IsLocalCityReady() && Manager->DaySystem
			&& Manager->DaySystem->TryGetDayNightDialAngle(Angle);
		if (bShowDial)
		{
			DayNightDial->SetRenderTransformAngle(Angle);
		}
		DayNightClip->SetVisibility(bShowDial ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		TimerText->SetRenderTranslation(FVector2D(0.0f, bShowDial ? DayNightDialSize * 0.5f - 28.0f : 0.0f));
	}
	if (TimerText)
	{
		TimerText->SetVisibility(bShowTimer ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (!bShowTimer)
	{
		if (CountdownText)
		{
			CountdownText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	const float Remaining = Manager->GetMatchRemainingSeconds();
	// 올림: 4.2초 남으면 5로 표시 → 실제로 0초가 되는 순간 00:00
	const int32 Seconds = FMath::CeilToInt(Remaining);

	// 시계 (초가 바뀔 때만 텍스트 갱신)
	if (TimerText)
	{
		if (Seconds != LastShownSeconds)
		{
			TimerText->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60)));
		}

		const bool bWarning = Seconds <= WarningSeconds && !Manager->IsMatchEnded();
		TimerText->SetColorAndOpacity(FSlateColor(bWarning ? WarningColor : NormalColor));

		// 경고 구간: 1초 주기로 밝기 맥동
		const float Frac = FMath::Frac(Remaining);
		TimerText->SetRenderOpacity(bWarning ? 0.55f + 0.45f * Frac : 1.0f);
	}

	// 시간 종료: 카운트다운 자리에 TIME UP 고정 표시 (로비로 이동할 때까지)
	if (CountdownText && Manager->IsMatchEnded())
	{
		if (!bShowingTimeUp)
		{
			bShowingTimeUp = true;
			CountdownText->SetText(TimeUpText);
			CountdownText->SetColorAndOpacity(FSlateColor(WarningColor));
			CountdownText->SetRenderScale(FVector2D(1.0f));
			CountdownText->SetRenderOpacity(1.0f);
			CountdownText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		LastShownSeconds = Seconds;
		return;
	}

	// 중앙 카운트다운 5 4 3 2 1 (0이 되면 사라짐)
	if (CountdownText)
	{
		const bool bCountdown = Seconds > 0 && Seconds <= CountdownSeconds && !Manager->IsMatchEnded();
		CountdownText->SetVisibility(bCountdown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

		if (bCountdown)
		{
			if (Seconds != LastShownSeconds)
			{
				CountdownText->SetText(FText::AsNumber(Seconds));
				CountdownText->SetColorAndOpacity(FSlateColor(WarningColor));
			}

			// 이 숫자가 나타난 뒤 지난 시간 (0~1)
			const float Elapsed = FMath::Clamp(static_cast<float>(Seconds) - Remaining, 0.0f, 1.0f);
			const float PopAlpha = FMath::Clamp(Elapsed / CountdownPopDuration, 0.0f, 1.0f);
			const float Scale = FMath::InterpEaseOut(CountdownPopScale, 1.0f, PopAlpha, 3.0f);
			CountdownText->SetRenderScale(FVector2D(Scale));

			const float FadeAlpha = FMath::Clamp((Elapsed - CountdownFadeStart) / (1.0f - CountdownFadeStart), 0.0f, 1.0f);
			CountdownText->SetRenderOpacity(1.0f - FadeAlpha);
		}
	}

	LastShownSeconds = Seconds;
}
