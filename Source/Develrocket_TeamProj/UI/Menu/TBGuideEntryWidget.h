#pragma once

#include "CoreMinimal.h"
#include "UI/Menu/TBMenuWidget.h"
#include "TBGuideEntryWidget.generated.h"

class UImage;
class UTextBlock;
struct FTBGuideEntry;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGuideEntryWidget : public UTBMenuWidget
{
	GENERATED_BODY()

public:
	void SetEntry(const FTBGuideEntry& Entry);

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionText;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> KeyIconImage;
};