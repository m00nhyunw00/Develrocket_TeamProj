#include "UI/Menu/TBGuideEntryWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Data/TBGuideEntry.h"

void UTBGuideEntryWidget::SetEntry(const FTBGuideEntry& Entry)
{
	// 아이콘이 없는 항목은 자리를 차지하지 않게 접음
	IconImage->SetBrushFromTexture(Entry.Icon);
	IconImage->SetVisibility(Entry.Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	TitleText->SetText(Entry.Title);
	DescriptionText->SetText(Entry.Description);

	// 키 아이콘이 있으면 이미지 우선, 없으면 글자, 둘 다 없으면(패시브) 키 칸 숨김
	const bool bUseKeyIcon = Entry.KeyIcon != nullptr;
	const bool bUseKeyText = !bUseKeyIcon && !Entry.Key.IsEmpty();

	if (KeyIconImage)
	{
		KeyIconImage->SetBrushFromTexture(Entry.KeyIcon);
		KeyIconImage->SetVisibility(bUseKeyIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (KeyText)
	{
		KeyText->SetText(Entry.Key);
		KeyText->SetVisibility(bUseKeyText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}