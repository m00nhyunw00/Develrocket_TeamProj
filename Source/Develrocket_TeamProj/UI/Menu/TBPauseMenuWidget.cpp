#include "UI/Menu/TBPauseMenuWidget.h"
#include "Components/Button.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/TBInputMode.h"


void UTBPauseMenuWidget::OpenPauseMenu()
{
	bCloseOnEscapeKeyUp = false;
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	
	SetVisibility(ESlateVisibility::Visible);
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
			ClosePauseMenu();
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
	UE_LOG(LogTemp, Log, TEXT("Guide Clicked"));
}

void UTBPauseMenuWidget::OnQuitButtonClicked()
{
	UKismetSystemLibrary::QuitGame(GetWorld(), GetOwningPlayer(), EQuitPreference::Quit, false);
}
