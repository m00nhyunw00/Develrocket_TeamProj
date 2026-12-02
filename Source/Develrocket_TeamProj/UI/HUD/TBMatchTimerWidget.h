#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBMatchTimerWidget.generated.h"

class UTextBlock;
class UFont;
class UCanvasPanel;
class UImage;
class UTexture2D;
class ATBLevelManager;

/**
 * 매치 남은 시간 (상단 mm:ss) + 종료 직전 카운트다운 (화면 중앙 5 4 3 2 1)
 * - 시간 값은 LevelManager가 복제한 종료 시각으로 각 클라이언트가 직접 계산 → 모두 같은 숫자
 * - WBP 없이도 동작하도록 텍스트를 C++에서 생성. WBP로 상속해 TimerText/CountdownText를 직접 배치하면 그걸 사용
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBMatchTimerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTBMatchTimerWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 상단 mm:ss
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimerText;

	// 중앙 카운트다운 숫자
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CountdownText;

	// 이 시간 이하로 남으면 시계를 경고 색으로 깜빡임
	UPROPERTY(EditAnywhere, Category = "Match Timer", meta = (ClampMin = "0", Units = "s"))
	int32 WarningSeconds = 30;

	// 이 시간 이하로 남으면 중앙 카운트다운 표시
	UPROPERTY(EditAnywhere, Category = "Match Timer", meta = (ClampMin = "0", Units = "s"))
	int32 CountdownSeconds = 5;

	UPROPERTY(EditAnywhere, Category = "Match Timer")
	FLinearColor NormalColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Match Timer")
	FLinearColor WarningColor = FLinearColor(1.0f, 0.12f, 0.08f);

	// 시계·카운트다운 글꼴 (기본: Cinzel Bold, 비우면 엔진 기본 Bold)
	UPROPERTY(EditAnywhere, Category = "Match Timer")
	TObjectPtr<UFont> TimerFont;

	// 시간 종료 시 중앙에 띄울 문구
	UPROPERTY(EditAnywhere, Category = "Match Timer")
	FText TimeUpText = FText::FromString(TEXT("TIME UP"));

	// 숫자가 바뀔 때 커졌다가 줄어드는 크기 (1이면 효과 없음)
	UPROPERTY(EditAnywhere, Category = "Match Timer", meta = (ClampMin = "1.0"))
	float CountdownPopScale = 1.8f;

private:
	void BuildDefaultLayout();
	void BuildDayNightDial(UCanvasPanel* Root);
	ATBLevelManager* ResolveLevelManager();

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DayNightDialTexture;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DayNightFrameTexture;
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> DayNightClip;
	UPROPERTY(Transient)
	TObjectPtr<UImage> DayNightDial;

	TWeakObjectPtr<ATBLevelManager> CachedLevelManager;
	float NextLevelManagerSearchTime = 0.0f;
	int32 LastShownSeconds = INDEX_NONE;
	bool bShowingTimeUp = false;
};
