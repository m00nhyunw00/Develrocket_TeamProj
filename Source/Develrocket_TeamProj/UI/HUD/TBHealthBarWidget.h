#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHealthBarWidget.generated.h"

class UProgressBar;
class UCanvasPanel;
class UTexture2D;
class UTextBlock;
UCLASS()

class DEVELROCKET_TEAMPROJ_API UTBHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetHealth(float CurrentHealth, float MaxHealth);
	void SetPowerGaugeRatio(float Ratio);
	void SetPowerVisible(bool bVisible);                    // 전장에서만 표시
	void RefreshSunBurn();                                  // 태양빛 피해 시 불 표시, 유지 시간 재시작

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 실루엣 뒤에 겹친 불꽃 이미지 (M_UI_SunBurn 플립북)
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> SunBurnEffect;

	// 마지막 태양빛 피해 후 불을 유지하는 시간, 1초 피해 주기보다 길어야 알림 사이에 깜빡이지 않음
	UPROPERTY(EditDefaultsOnly, Category = "SunBurn", meta = (ClampMin = "1.0", Units = "s"))
	float SunBurnHoldTime = 1.3f;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> PowerOutline;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;                    // "현재 / 최대" 체력 숫자

	// 노란 테두리 이미지의 투명 여백 보정: 강화 0·최대일 때 표시 비율
	UPROPERTY(EditDefaultsOnly, Category = "PowerFill", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PowerFillStart = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "PowerFill", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PowerFillEnd = 1.0f;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProgressBar> HealthBar;
	
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCanvasPanel> TickLayer;
	
	UPROPERTY(EditDefaultsOnly, Category = "HealthTick")
	TObjectPtr<UTexture2D> TickTexture;
	
	UPROPERTY(EditDefaultsOnly, Category = "HealthTick")
	float TickInterval = 20.0f;

	// 이미지 투명 여백 보정: 체력 0·가득일 때의 ProgressBar 표시 비율 (기본값은 가로 프레임 기준)
	UPROPERTY(EditDefaultsOnly, Category = "HealthFill", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FillStart = 176.0f / 1600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "HealthFill", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FillEnd = 1425.0f / 1600.0f;

private:
	void RebuildTicks(float MaxHealth);
	void HideSunBurn();

	FTimerHandle SunBurnTimer;

	static constexpr float TickHalfWidth = 14.0f / 1600.0f;
	static constexpr float TickTop = 156.0f / 400.0f;
	static constexpr float TickBottom = 244.0f / 400.0f;
	
	float CachedMaxHealth = -1.0f;
};
