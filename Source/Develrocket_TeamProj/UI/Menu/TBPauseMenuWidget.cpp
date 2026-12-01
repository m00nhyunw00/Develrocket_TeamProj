#include "UI/Menu/TBPauseMenuWidget.h"
#include "Components/Button.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/TBInputMode.h"
#include "Framework/TBPlayerState.h"
#include "Data/TBCharacterClassData.h"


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
	// 직업은 폰이 아니라 PlayerState의 ClassData로 판단 (폰은 리스폰·직업 교체 중 없을 수 있음)
	const ATBPlayerState* PS = GetOwningPlayerState<ATBPlayerState>();
	const UTBCharacterClassData* ClassData = PS ? PS->GetClassData() : nullptr;
	if (!ClassData)
	{
		return;
	}

	// TODO: UTBGuideWidget 완성 후 GuideWidget->Setup(ClassData) 호출하고 표시
	UE_LOG(LogTemp, Log, TEXT("Guide Clicked: %s (항목 %d개)"),
		*ClassData->DisplayName.ToString(), ClassData->GuideEntries.Num());
}

void UTBPauseMenuWidget::OnQuitButtonClicked()
{
	UKismetSystemLibrary::QuitGame(GetWorld(), GetOwningPlayer(), EQuitPreference::Quit, false);
}
