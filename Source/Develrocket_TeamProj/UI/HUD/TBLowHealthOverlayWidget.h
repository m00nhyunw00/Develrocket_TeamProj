#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBLowHealthOverlayWidget.generated.h"

class USoundBase;

class UAudioComponent;
class UImage;
class UWidgetAnimation;
class UTexture2D;
UCLASS()

class DEVELROCKET_TEAMPROJ_API UTBLowHealthOverlayWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void SetHealth(float CurrentHealth, float MaxHealth);

	// 피격 순간 화면 가장자리 핏자국을 잠깐 띄웠다가 서서히 지움 (연속 피격 시 다시 처음부터)
	void PlayDamageFlash();

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 피격 순간 표시할 이미지 (WBP에서 텍스처 지정, 평소 숨김)
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> DamageFlash;

	// 피격 직후 최대 불투명도와 사라지기까지 걸리는 시간
	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DamageFlashOpacity = 0.8f;

	UPROPERTY(EditDefaultsOnly, Category="UI", meta=(ClampMin="0.01", Units="s"))
	float DamageFlashDuration = 0.5f;

	float DamageFlashRemaining = 0.f;

	//HUD의 심장박동을 위한 변수 값
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> BloodOverlay;
	UPROPERTY(Transient, meta=(BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> HeartbeatAnim;
	UPROPERTY(EditDefaultsOnly, Category="UI")
	float LowHealthThreshold = 0.3f;
	
	//HUD 저체력일때 심장박동을 위한 함수
	void UpdateLowHealthEffect(float HealthPercent);
	
	//HUD 저체력시 핏빛 애니메이션을 위한 텍스처 배열
	UPROPERTY(EditDefaultsOnly, Category="UI")
	TArray<TObjectPtr<UTexture2D>> BloodStageTextures;
	int32 CurrentBloodStage = INDEX_NONE;

	virtual void NativeDestruct() override;

	// 저체력 구간 동안 심장박동 루프 재생·정지 (같은 상태 재요청 무시)
	void SetHeartbeatSoundActive(bool bActive);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeartbeatSound;

	// 저체력 구간 동안 반복할 심장박동 (Looping 사운드, WBP에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> HeartbeatLoopSound;
};