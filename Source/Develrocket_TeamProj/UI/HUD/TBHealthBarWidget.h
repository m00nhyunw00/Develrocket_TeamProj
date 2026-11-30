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
	void SetPowerDamageMultiplier(float DamageMultiplier);   // 피해량 강화 → 노란 테두리 갱신
	void SetPowerVisible(bool bVisible);                    // 전장에서만 표시

protected:
	virtual void NativeConstruct() override;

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

	static constexpr float TickHalfWidth = 14.0f / 1600.0f;
	static constexpr float TickTop = 156.0f / 400.0f;
	static constexpr float TickBottom = 244.0f / 400.0f;
	
	float CachedMaxHealth = -1.0f;
};