#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBAmmoWidget.generated.h"

class USoundBase;

class UTextBlock;
class UProgressBar;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBAmmoWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAmmo(int32 CurrentAmmo, int32 AmmoAtLastReload, int32 MagazineSize, bool bCanReload);
	void SetPowerGaugeRatio(float Ratio);                    // 피해량 강화: 무기 아이콘이 왼쪽→오른쪽으로 보라색으로 차오름

protected:
	// 무기 아이콘 자리의 강화 게이지 (배경 = 흰 아이콘, 채움 = 보라 아이콘, LeftToRight)
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> PowerIcon;

	// 아이콘 이미지의 좌우 투명 여백 보정: 강화 0·최대일 때 표시 비율 (직업 Ammo WBP마다 지정)
	UPROPERTY(EditDefaultsOnly, Category="PowerFill", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PowerFillStart = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="PowerFill", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PowerFillEnd = 1.0f;

	//재장전 피드백을 위한 값
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> ReloadText;
	UPROPERTY(EditDefaultsOnly, Category="UI")
	float LowAmmoRatio = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor AmmoNormalColor = FLinearColor(0.85f, 0.81f, 0.75f, 1.f);
	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor AmmoLowColor = FLinearColor(0.70f, 0.13f, 0.23f, 1.f);
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> AmmoText;

	// 근접 직업(아마나이): 탄약 수를 쓰지 않고 WBP에 배치한 ∞·무기 아이콘을 그대로 둠, NO AMMO/RELOAD도 안 띄움
	UPROPERTY(EditDefaultsOnly, Category="UI")
	bool bInfiniteAmmo = false;

	// 강화 게이지가 가득 찬 상태인지 (가득 차는 순간에만 소리 재생)
	bool bPowerGaugeFull = false;

	// 강화 게이지가 가득 찬 순간 소리 (WBP에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> PowerGaugeFullSound;
};
