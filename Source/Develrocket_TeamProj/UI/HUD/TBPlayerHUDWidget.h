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
class UTBInvulnerableWidget;
class UTexture2D;
class UImage;
struct FTBSkillUIInfo;

// 조준(State.Aiming) 중 조준선 표시 방식, 직업 HUD BP에서 선택
UENUM()
enum class ETBAimCrosshairStyle : uint8
{
	DefaultSpread,   // 직업별 조준선을 숨기고 기본(퍼지는) 조준선 표시
	ShrinkHip,       // 직업별 조준선을 유지한 채 크기만 줄임 (블랙우드)
	CenterDot        // 평소 조준선(직업별, 없으면 기본)을 숨기고 가운데 점만 표시 (크로우)
};

/**
 *
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void ShowPowerPanel();                                   // 전장에서 체력 실루엣의 피해량 강화 표시를 켬
	void SetPowerGaugeRatio(float Ratio);
	void SetHealth(float CurrentHealth, float MaxHealth);
	void SetCrosshairSpread(float Spread);
	void NotifyShotFired();
	void SetAiming(bool bIsAiming);                          // 평소엔 직업별 조준선, 조준 중엔 기본(퍼지는) 조준선
	void SetShowHitMarker(bool bIsKill, uint8 HitIndex);     // 명중 피드백 (직업별 조준선이 처리하면 공통 HitMarker 생략)
	void SetAmmo(int32 CurrentAmmo, int32 AmmoAtLastReload, int32 MagazineSize, bool bCanReload);
	void SetSkill(int32 Index, UTexture2D* Icon, const FText& Key);
	void SetSkills(const TArray<FTBSkillUIInfo>& Skills);
	void SetSkillCooldownRemaining(int32 Index, float RemainingSeconds);
	void SetSkillActive(int32 Index, bool bActive);          // 지속형 스킬 켜짐 → 아이콘 위 불꽃
	void ShowInteractPrompt(const FText& Key, const FText& Prompt);
	void HideInteractPrompt();
	void AddDamageIndicator(const FVector& Origin, AActor* Source);
	void AddSunlightDamage(const FVector& SunOrigin, AActor* Source);   // 피해 HUD + 체력 실루엣 불
	void SetInvulnerableRemaining(float Remaining, float Duration);     // 시간제 무적 아이콘 (0이면 숨김)

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// 조준하지 않을 때 보여줄 직업별 조준선 위젯. 조준(State.Aiming) 중에는 기본(퍼지는) 조준선으로 바뀜
	// (비우면 항상 기본 조준선)
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	TSubclassOf<UUserWidget> HipCrosshairClass;

	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	FVector2D HipCrosshairSize = FVector2D(100.0f, 100.0f);   // ProHUD 위젯 디자인 크기 (루트가 Canvas라 크기를 직접 지정)

	// 조준 중 조준선 표시 방식 (직업별 조준선이 있을 때만 적용)
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	ETBAimCrosshairStyle AimCrosshairStyle = ETBAimCrosshairStyle::DefaultSpread;

	// ShrinkHip: 조준 중 직업별 조준선 배율과 변화 속도
	UPROPERTY(EditDefaultsOnly, Category = "Aim", meta = (EditCondition = "AimCrosshairStyle == ETBAimCrosshairStyle::ShrinkHip", ClampMin = "0.05", ClampMax = "1.0"))
	float AimHipCrosshairScale = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Aim", meta = (EditCondition = "AimCrosshairStyle == ETBAimCrosshairStyle::ShrinkHip", ClampMin = "0.0"))
	float AimScaleInterpSpeed = 15.0f;

	// CenterDot: 조준 중 가운데 점의 색과 크기
	UPROPERTY(EditDefaultsOnly, Category = "Aim", meta = (EditCondition = "AimCrosshairStyle == ETBAimCrosshairStyle::CenterDot"))
	FLinearColor AimDotColor = FLinearColor(0.85f, 0.05f, 0.05f, 1.0f);

	UPROPERTY(EditDefaultsOnly, Category = "Aim", meta = (EditCondition = "AimCrosshairStyle == ETBAimCrosshairStyle::CenterDot"))
	FVector2D AimDotSize = FVector2D(4.0f, 4.0f);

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
	// 직업별 HUD WBP마다 넣어야 해서 Optional (없는 WBP는 표시만 생략)
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTBInvulnerableWidget> InvulnerableIndicator;

private:
	// 기본 조준선과 같은 캔버스 정중앙에 위젯을 만들어 붙임
	UUserWidget* AddCenteredWidget(TSubclassOf<UUserWidget> WidgetClass, const FVector2D& Size);

	// 이미 만든 위젯을 기본 조준선 캔버스 정중앙에 붙임, 캔버스가 없으면 false
	bool AttachToCrosshairCanvas(UWidget* Widget, const FVector2D& Size);

	// CenterDot용 둥근 점 이미지 생성 (처음엔 숨김)
	UImage* CreateAimDot();

	UPROPERTY(Transient)
	TObjectPtr<UImage> AimDotImage;

	// ShrinkHip: 직업별 조준선의 목표·현재 배율
	float TargetHipCrosshairScale = 1.0f;
	float CurrentHipCrosshairScale = 1.0f;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HipCrosshairWidget;
};
