#include "UI/HUD/TBPlayerHUDWidget.h"

#include "UI/HUD/TBSkillBarWidget.h"
#include "UI/HUD/TBLowHealthOverlayWidget.h"
#include "UI/HUD/TBCrosshairWidget.h"
#include "UI/HUD/TBHealthBarWidget.h"
#include "UI/HUD/TBAmmoWidget.h"
#include "UI/HUD/TBHitMarkerWidget.h"
#include "UI/HUD/TBHitReactiveCrosshair.h"
#include "UI/Interact/TBInteractPromptWidget.h"
#include "UI/HUD/TBDamageIndicatorWidget.h"
#include "UI/HUD/TBInvulnerableWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"

void UTBPlayerHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 직업 HUD에 지정된 경우에만 기본 조준선과 같은 캔버스 중앙에 만들어 둠
	HipCrosshairWidget = AddCenteredWidget(HipCrosshairClass, HipCrosshairSize);

	// CenterDot은 직업별 조준선이 없으면 기본 조준선을 평소 조준선으로 쓰므로 조준선 지정과 무관하게 점 생성
	if (AimCrosshairStyle == ETBAimCrosshairStyle::CenterDot)
	{
		AimDotImage = CreateAimDot();
	}

	if (HipCrosshairWidget || AimDotImage)
	{
		SetAiming(false);                                            // 시작은 평소 조준선
	}
}

void UTBPlayerHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// ShrinkHip: 목표 배율에 도착했으면 매 프레임 갱신 생략
	if (!HipCrosshairWidget || FMath::IsNearlyEqual(CurrentHipCrosshairScale, TargetHipCrosshairScale, 0.001f))
	{
		return;
	}

	CurrentHipCrosshairScale = FMath::FInterpTo(CurrentHipCrosshairScale, TargetHipCrosshairScale, InDeltaTime, AimScaleInterpSpeed);
	HipCrosshairWidget->SetRenderScale(FVector2D(CurrentHipCrosshairScale));
}

UUserWidget* UTBPlayerHUDWidget::AddCenteredWidget(TSubclassOf<UUserWidget> WidgetClass, const FVector2D& Size)
{
	if (!WidgetClass || !WidgetTree)
	{
		return nullptr;
	}

	UUserWidget* NewWidget = WidgetTree->ConstructWidget<UUserWidget>(WidgetClass);
	NewWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	return AttachToCrosshairCanvas(NewWidget, Size) ? NewWidget : nullptr;
}

bool UTBPlayerHUDWidget::AttachToCrosshairCanvas(UWidget* Widget, const FVector2D& Size)
{
	UCanvasPanel* Canvas = Crosshair ? Cast<UCanvasPanel>(Crosshair->GetParent()) : nullptr;
	if (!Widget || !Canvas)
	{
		return false;
	}

	UCanvasPanelSlot* NewSlot = Canvas->AddChildToCanvas(Widget);
	if (const UCanvasPanelSlot* CrosshairSlot = Cast<UCanvasPanelSlot>(Crosshair->Slot))
	{
		NewSlot->SetZOrder(CrosshairSlot->GetZOrder());
	}
	NewSlot->SetAnchors(FAnchors(0.5f, 0.5f));                       // 화면 정중앙
	NewSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	NewSlot->SetPosition(FVector2D::ZeroVector);
	NewSlot->SetSize(Size);
	return true;
}

UImage* UTBPlayerHUDWidget::CreateAimDot()
{
	if (!WidgetTree)
	{
		return nullptr;
	}

	// 텍스처 없이 RoundedBox 브러시로 반지름을 높이의 절반으로 둥글려 원형 점을 그림
	FSlateBrush DotBrush;
	DotBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	DotBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	DotBrush.TintColor = FSlateColor(AimDotColor);
	DotBrush.ImageSize = AimDotSize;

	UImage* Dot = WidgetTree->ConstructWidget<UImage>();
	Dot->SetBrush(DotBrush);
	Dot->SetVisibility(ESlateVisibility::Collapsed);
	return AttachToCrosshairCanvas(Dot, AimDotSize) ? Dot : nullptr;
}

void UTBPlayerHUDWidget::ShowPowerPanel()
{
	// 피해량 강화는 탄약 위젯의 무기 아이콘이 보라색으로 차오르는 것으로 표시
	// 무기 아이콘은 로비에서도 항상 보이므로 따로 켤 것이 없음 (실루엣 테두리는 사용하지 않아 계속 숨김)
}

void UTBPlayerHUDWidget::SetPowerGaugeRatio(float Ratio)
{
	if (Ammo)
	{
		Ammo->SetPowerGaugeRatio(Ratio);
	}
}

void UTBPlayerHUDWidget::SetHealth(float CurrentHealth, float MaxHealth)
{
	if (HealthBar)
	{
		HealthBar->SetHealth(CurrentHealth, MaxHealth);
	}
	
	if (LowHealthOverlay)
	{
		LowHealthOverlay->SetHealth(CurrentHealth, MaxHealth);
	}	
}

void UTBPlayerHUDWidget::SetCrosshairSpread(float Spread)
{
	if (!Crosshair)
	{
		return;
	}
	Crosshair->SetCrosshairSpread(Spread);		
}

void UTBPlayerHUDWidget::NotifyShotFired()
{
	if (Crosshair)
	{
		Crosshair->NotifyShotFired();
	}
}

void UTBPlayerHUDWidget::SetInvulnerableRemaining(float Remaining, float Duration)
{
	if (InvulnerableIndicator)
	{
		InvulnerableIndicator->SetRemaining(Remaining, Duration);
	}
}

void UTBPlayerHUDWidget::SetAiming(bool bIsAiming)
{
	if (AimCrosshairStyle == ETBAimCrosshairStyle::CenterDot)
	{
		// 평소 조준선: 직업별 조준선이 있으면 그것, 없으면 기본(퍼지는) 조준선 / 조준 중: 가운데 점만 표시
		if (HipCrosshairWidget)
		{
			HipCrosshairWidget->SetVisibility(bIsAiming ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
			if (Crosshair)
			{
				Crosshair->SetRenderOpacity(0.0f);
			}
		}
		else if (Crosshair)
		{
			Crosshair->SetRenderOpacity(bIsAiming ? 0.0f : 1.0f);
		}

		if (AimDotImage)
		{
			AimDotImage->SetVisibility(bIsAiming ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		return;
	}

	// 평소 조준선이 없는 직업(아마나이 등)은 항상 기본 조준선 그대로
	if (!HipCrosshairWidget)
	{
		return;
	}

	switch (AimCrosshairStyle)
	{
	case ETBAimCrosshairStyle::ShrinkHip:
		// 직업별 조준선은 계속 표시, 배율만 NativeTick에서 목표값으로 보간
		HipCrosshairWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
		TargetHipCrosshairScale = bIsAiming ? AimHipCrosshairScale : 1.0f;
		if (Crosshair)
		{
			Crosshair->SetRenderOpacity(0.0f);
		}
		break;

	default:
		// 평소: 직업별 조준선 / 조준 중: 기본(퍼지는) 조준선
		HipCrosshairWidget->SetVisibility(bIsAiming ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (Crosshair)
		{
			Crosshair->SetRenderOpacity(bIsAiming ? 1.0f : 0.0f);
		}
		break;
	}
}

void UTBPlayerHUDWidget::SetShowHitMarker(bool bIsKill, uint8 HitIndex)
{
	// 직업별 조준선이 명중을 직접 표시하면(아마나이 1·2타) 공통 HitMarker는 생략
	if (ITBHitReactiveCrosshair* HitReactive = Cast<ITBHitReactiveCrosshair>(HipCrosshairWidget))
	{
		if (HitReactive->OnAttackHit(HitIndex, bIsKill))
		{
			return;
		}
	}

	if (HitMarker)
	{
		HitMarker->SetShowHitMarker(bIsKill);
	}
}

void UTBPlayerHUDWidget::SetAmmo(int32 CurrentAmmo, int32 AmmoAtLastReload, int32 MagazineSize, bool bCanReload)
{
	if (Ammo)
	{
		Ammo->SetAmmo(CurrentAmmo, AmmoAtLastReload, MagazineSize, bCanReload);
	}
}

void UTBPlayerHUDWidget::SetSkill(int32 Index, UTexture2D* Icon, const FText& Key)
{
	if (!SkillBar)
	{
		return;
	}
	
	SkillBar->SetSkill(Index, Icon, Key);
}

void UTBPlayerHUDWidget::SetSkills(const TArray<FTBSkillUIInfo>& Skills)
{
	if (!SkillBar)
	{
		return;
	}
	SkillBar->SetSkills(Skills);
}

void UTBPlayerHUDWidget::SetSkillCooldownRemaining(int32 Index, float RemainingSeconds)
{
	if (!SkillBar)
	{
		return;
	}
	SkillBar->SetSkillCooldownRemaining(Index, RemainingSeconds);
}

void UTBPlayerHUDWidget::SetSkillActive(int32 Index, bool bActive)
{
	if (SkillBar)
	{
		SkillBar->SetSkillActive(Index, bActive);
	}
}

void UTBPlayerHUDWidget::ShowInteractPrompt(const FText& Key, const FText& Prompt)
{
	if (InteractPrompt)
	{
		InteractPrompt->ShowPrompt(Key, Prompt);
	}
}

void UTBPlayerHUDWidget::HideInteractPrompt()
{
	if (InteractPrompt)
	{
		InteractPrompt->HidePrompt();
	}
}

void UTBPlayerHUDWidget::AddDamageIndicator(const FVector& Origin, AActor* Source)
{
	if (DamageIndicator)
	{
		DamageIndicator->AddIndicator(Origin, Source);
	}

	// 혈액 소모(재장전·스킬)와 구분되도록 실제 피격 알림에서만 화면 핏자국 표시
	if (LowHealthOverlay)
	{
		LowHealthOverlay->PlayDamageFlash();
	}
}

void UTBPlayerHUDWidget::AddSunlightDamage(const FVector& SunOrigin, AActor* Source)
{
	// 방향 호 + 핏자국은 일반 피격과 동일하게 재사용
	AddDamageIndicator(SunOrigin, Source);

	if (HealthBar)
	{
		HealthBar->RefreshSunBurn();
	}
}



