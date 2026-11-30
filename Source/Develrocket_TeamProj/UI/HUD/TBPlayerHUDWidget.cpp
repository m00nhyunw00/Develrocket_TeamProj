#include "UI/HUD/TBPlayerHUDWidget.h"

#include "UI/HUD/TBSkillBarWidget.h"
#include "UI/HUD/TBLowHealthOverlayWidget.h"
#include "UI/HUD/TBCrosshairWidget.h"
#include "UI/HUD/TBHealthBarWidget.h"
#include "UI/HUD/TBAmmoWidget.h"
#include "UI/HUD/TBHitMarkerWidget.h"
#include "UI/Interact/TBInteractPromptWidget.h"
#include "UI/HUD/TBDamageIndicatorWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"

void UTBPlayerHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 직업 HUD에 지정된 경우에만 기본 조준선과 같은 캔버스 중앙에 만들어 둠
	HipCrosshairWidget = AddCenteredWidget(HipCrosshairClass, HipCrosshairSize);
	HitIndicatorWidget = AddCenteredWidget(HitIndicatorClass, HitIndicatorSize);

	if (HipCrosshairWidget)
	{
		SetAiming(false);                                            // 시작은 평소 조준선
	}
}

UUserWidget* UTBPlayerHUDWidget::AddCenteredWidget(TSubclassOf<UUserWidget> WidgetClass, const FVector2D& Size)
{
	if (!WidgetClass || !Crosshair || !WidgetTree)
	{
		return nullptr;
	}

	UCanvasPanel* Canvas = Cast<UCanvasPanel>(Crosshair->GetParent());
	if (!Canvas)
	{
		return nullptr;
	}

	UUserWidget* NewWidget = WidgetTree->ConstructWidget<UUserWidget>(WidgetClass);
	NewWidget->SetVisibility(ESlateVisibility::HitTestInvisible);

	UCanvasPanelSlot* NewSlot = Canvas->AddChildToCanvas(NewWidget);
	if (const UCanvasPanelSlot* CrosshairSlot = Cast<UCanvasPanelSlot>(Crosshair->Slot))
	{
		NewSlot->SetZOrder(CrosshairSlot->GetZOrder());
	}
	NewSlot->SetAnchors(FAnchors(0.5f, 0.5f));                       // 화면 정중앙
	NewSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	NewSlot->SetPosition(FVector2D::ZeroVector);
	NewSlot->SetSize(Size);
	return NewWidget;
}

void UTBPlayerHUDWidget::ShowPowerPanel()
{
	// 피해량 강화는 체력 실루엣의 노란 테두리·숫자로 표시 (기존 스킬바 옆 패널 대체)
	if (HealthBar)
	{
		HealthBar->SetPowerVisible(true);
	}
}

void UTBPlayerHUDWidget::SetPowerDamageMultiplier(float DamageMultiplier)
{
	if (HealthBar)
	{
		HealthBar->SetPowerDamageMultiplier(DamageMultiplier);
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

void UTBPlayerHUDWidget::SetAiming(bool bIsAiming)
{
	// 평소 조준선이 없는 직업(아마나이 등)은 항상 기본 조준선 그대로
	if (!HipCrosshairWidget)
	{
		return;
	}

	// 평소: 직업별 조준선 / 조준 중: 기본(퍼지는) 조준선
	HipCrosshairWidget->SetVisibility(bIsAiming ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (Crosshair)
	{
		Crosshair->SetRenderOpacity(bIsAiming ? 1.0f : 0.0f);
	}
}

void UTBPlayerHUDWidget::SetShowHitMarker(bool bIsKill)
{
	// 직업별 히트 인디케이터가 있으면 그 BP의 재생 이벤트를 호출 (인자 없는 Custom Event만 허용)
	if (HitIndicatorWidget)
	{
		UFunction* PlayEvent = HitIndicatorWidget->FindFunction(HitIndicationEventName);
		if (PlayEvent && PlayEvent->NumParms == 0)
		{
			HitIndicatorWidget->SetColorAndOpacity(bIsKill ? HitIndicatorKillColor : FLinearColor::White);
			HitIndicatorWidget->ProcessEvent(PlayEvent, nullptr);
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
}



