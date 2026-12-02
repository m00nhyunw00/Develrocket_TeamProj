#pragma once

#include "CoreMinimal.h"
#include "UI/Menu/TBMenuWidget.h"
#include "TBGuideWidget.generated.h"

class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UTBCharacterClassData;
class UTBGuideEntryWidget;

// 뒤로가기 요청 (가이드는 누가 자신을 띄웠는지 모르고 요청만 알림)
DECLARE_MULTICAST_DELEGATE(FTBOnGuideBackRequested);

// 직업 DA의 가이드 내용을 보여주는 화면
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGuideWidget : public UTBMenuWidget
{
	GENERATED_BODY()

public:
	// 열 때마다 호출해 현재 직업 기준으로 다시 채움
	void Setup(const UTBCharacterClassData* ClassData);

	FTBOnGuideBackRequested OnBackRequested;

protected:
	virtual void NativeOnInitialized() override;

	// 항목 한 줄로 생성할 위젯 (WBP_GuideEntry)
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	TSubclassOf<UTBGuideEntryWidget> EntryWidgetClass;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ClassNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SummaryText;

	// 직업 그림 (DA의 Portrait). 없어도 동작
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;

	// ScrollBox든 VerticalBox든 디자인에서 고를 수 있게 패널 공통 타입
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> EntryList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BackButton;

private:
	UFUNCTION()
	void OnBackButtonClicked();
};