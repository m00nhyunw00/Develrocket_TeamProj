#include "UI/Menu/TBPauseMenuWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/Button.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/TBInputMode.h"
#include "Framework/TBPlayerState.h"
#include "Data/TBCharacterClassData.h"
#include "UI/Menu/TBGuideWidget.h"


void UTBPauseMenuWidget::OpenPauseMenu()
{
	bCloseOnEscapeKeyUp = false;
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	
	UGameplayStatics::PlaySound2D(this, OpenSound);
	SetVisibility(ESlateVisibility::Visible);
	ShowMenuPanel();
	TBInputMode::SetUIOnly(PC, TakeWidget());
}

void UTBPauseMenuWidget::ClosePauseMenu()
{
	bCloseOnEscapeKeyUp = false;
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	
	UGameplayStatics::PlaySound2D(this, CloseSound);
	SetVisibility(ESlateVisibility::Collapsed);
	TBInputMode::SetGameOnly(PC);
}

void UTBPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	
	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddDynamic(this, &UTBPauseMenuWidget::OnResumeButtonClicked);
	}
	if (GuideButton)
	{
		GuideButton->OnClicked.AddDynamic(this, &UTBPauseMenuWidget::OnGuideButtonClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddDynamic(this, &UTBPauseMenuWidget::OnQuitButtonClicked);
	}
	GuideWidget->OnBackRequested.AddUObject(this, &UTBPauseMenuWidget::HandleGuideBackRequested);
	GuideWidget->SetVisibility(ESlateVisibility::Collapsed);
}

FReply UTBPauseMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 반복 입력이 게임으로 넘어가지 않도록 키를 놓을 때까지 UI 입력 유지
	if (IsVisible() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (!InKeyEvent.IsRepeat())
		{
			bCloseOnEscapeKeyUp = true;
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UTBPauseMenuWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsVisible() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		// 메뉴를 처음 연 Escape의 해제는 닫기 예약 없이 소모
		if (bCloseOnEscapeKeyUp)
		{
			// 가이드 메뉴에서는 메뉴 닫기 대신 한 단계 뒤로
			if (IsGuideOpen())
			{
				bCloseOnEscapeKeyUp = false;
				ShowMenuPanel();
			}
			else
			{
				ClosePauseMenu();
			}
		}
		return FReply::Handled();
	}
	return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}

void UTBPauseMenuWidget::OnResumeButtonClicked()
{
	ClosePauseMenu();
}

void UTBPauseMenuWidget::OnGuideButtonClicked()
{
	// 직업은 폰이 아니라 PlayerState의 ClassData로 판단 (폰은 리스폰·직업 교체 중 없을 수 있음)
	const ATBPlayerState* PS = GetOwningPlayerState<ATBPlayerState>();
	const UTBCharacterClassData* ClassData = PS ? PS->GetClassData() : nullptr;
	if (!ClassData)
	{
		return;
	}

	ShowGuide(ClassData);
}

void UTBPauseMenuWidget::OnQuitButtonClicked()
{
	UKismetSystemLibrary::QuitGame(GetWorld(), GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UTBPauseMenuWidget::ShowMenuPanel()
{
	GuideWidget->SetVisibility(ESlateVisibility::Collapsed);
	MenuPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	
	SetFocus();
}

void UTBPauseMenuWidget::ShowGuide(const UTBCharacterClassData* ClassData)
{
	GuideWidget->Setup(ClassData);

	MenuPanel->SetVisibility(ESlateVisibility::Collapsed);
	GuideWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SetFocus();
}

bool UTBPauseMenuWidget::IsGuideOpen() const
{
	return GuideWidget->IsVisible();
}

void UTBPauseMenuWidget::HandleGuideBackRequested()
{
	ShowMenuPanel();
}