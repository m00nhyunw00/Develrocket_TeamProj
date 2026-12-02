#pragma once

#include "CoreMinimal.h"
#include "UI/Menu/TBMenuWidget.h"
#include "TBPauseMenuWidget.generated.h"

class USoundBase;

class UButton;
class UWidget;
class UTBCharacterClassData;
class UTBGuideWidget;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBPauseMenuWidget : public UTBMenuWidget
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
	
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UWidget> MenuPanel;
	
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTBGuideWidget> GuideWidget;
	
	// 메뉴 열기·닫기 소리 (WBP에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> CloseSound;

private:
	bool bCloseOnEscapeKeyUp = false;

	UFUNCTION()
	void OnResumeButtonClicked();
	UFUNCTION()
	void OnGuideButtonClicked();
	UFUNCTION()
	void OnQuitButtonClicked();
	
	void ShowMenuPanel();
	void ShowGuide(const UTBCharacterClassData* ClassData);
	bool IsGuideOpen() const;
	
	// GuideWidget의 뒤로가기 요청
	void HandleGuideBackRequested();
};
