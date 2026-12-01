#include "UI/Menu/TBPauseMenuWidget.h"
#include "Components/Button.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Framework/TBPlayerState.h"
#include "Data/TBCharacterClassData.h"


void UTBPauseMenuWidget::OpenPauseMenu()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	
	SetVisibility(ESlateVisibility::Visible);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(TakeWidget());
	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(true);
}

void UTBPauseMenuWidget::ClosePauseMenu()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return;
	}
	
	SetVisibility(ESlateVisibility::Collapsed);
	FInputModeGameOnly InputMode;
	PC->SetInputMode(InputMode);
	PC->SetShowMouseCursor(false);
}

void UTBPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	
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