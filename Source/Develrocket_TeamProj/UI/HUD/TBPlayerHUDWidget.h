#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBPlayerHUDWidget.generated.h"

class UTBAmmoWidget;
class UTBHealthBarWidget;
class UTBCrosshairWidget;
class UTBHitMarkerWidget;
class UTBLowHealthOverlayWidget;
class UTBSkillBarWidget;
class UTBInteractPromptWidget;
class UTBDamageIndicatorWidget;
class UTexture2D;
struct FTBSkillUIInfo;

/**
 *
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void ShowPowerPanel();                                   // 전장에서 체력 실루엣의 피해량 강화 표시를 켬
	void SetPowerDamageMultiplier(float DamageMultiplier);   // 체력 실루엣의 노란 테두리·숫자로 전달
	void SetHealth(float CurrentHealth, float MaxHealth);
	void SetCrosshairSpread(float Spread);
	void NotifyShotFired();
	void SetAiming(bool bIsAiming);                          // 평소엔 직업별 조준선, 조준 중엔 기본(퍼지는) 조준선
	void SetShowHitMarker(bool bIsKill);                     // 명중 피드백 (직업별 히트 인디케이터 우선)
	void SetAmmo(int32 CurrentAmmo, int32 AmmoAtLastReload, int32 MagazineSize, bool bCanReload);
	void SetSkill(int32 Index, UTexture2D* Icon, const FText& Key);
	void SetSkills(const TArray<FTBSkillUIInfo>& Skills);
	void SetSkillCooldownRemaining(int32 Index, float RemainingSeconds);
	void ShowInteractPrompt(const FText& Key, const FText& Prompt);
	void HideInteractPrompt();
	void AddDamageIndicator(const FVector& Origin, AActor* Source);

protected:
	virtual void NativeOnInitialized() override;

	// 조준하지 않을 때 보여줄 직업별 조준선 위젯. 조준(State.Aiming) 중에는 기본(퍼지는) 조준선으로 바뀜
	// (비우면 항상 기본 조준선)
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	TSubclassOf<UUserWidget> HipCrosshairClass;

	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	FVector2D HipCrosshairSize = FVector2D(100.0f, 100.0f);   // ProHUD 위젯 디자인 크기 (루트가 Canvas라 크기를 직접 지정)

	// 명중 시 재생할 직업별 히트 인디케이터 위젯 (비우면 기본 HitMarker 사용)
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	TSubclassOf<UUserWidget> HitIndicatorClass;

	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	FVector2D HitIndicatorSize = FVector2D(100.0f, 100.0f);

	// 히트 인디케이터 BP의 재생 이벤트 이름 (ProHUD 위젯은 AddHitIndication, 인자 없음)
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	FName HitIndicationEventName = TEXT("AddHitIndication");

	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	FLinearColor HitIndicatorKillColor = FLinearColor(0.7f, 0.13f, 0.23f, 1.0f);   // 처치 시 색 (평소는 위젯 원래 색)

	//부품 조립을 위한 값
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTBAmmoWidget> Ammo;
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTBHealthBarWidget> HealthBar;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTBCrosshairWidget> Crosshair;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTBHitMarkerWidget> HitMarker;
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTBLowHealthOverlayWidget> LowHealthOverlay;
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTBSkillBarWidget> SkillBar;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTBInteractPromptWidget> InteractPrompt;
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTBDamageIndicatorWidget> DamageIndicator;

private:
	// 기본 조준선과 같은 캔버스 정중앙에 위젯을 만들어 붙임
	UUserWidget* AddCenteredWidget(TSubclassOf<UUserWidget> WidgetClass, const FVector2D& Size);

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HipCrosshairWidget;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HitIndicatorWidget;
};
