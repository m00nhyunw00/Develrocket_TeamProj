#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBPauseMenuWidget.generated.h"

class UButton;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void OpenPauseMenu();
	void ClosePauseMenu();
	
protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ResumeButton;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> GuideButton;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> QuitButton;
	
private:
	bool bCloseOnEscapeKeyUp = false;

	UFUNCTION()
	void OnResumeButtonClicked();
	UFUNCTION()
	void OnGuideButtonClicked();
	UFUNCTION()
	void OnQuitButtonClicked();
};
