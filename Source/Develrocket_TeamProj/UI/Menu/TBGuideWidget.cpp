#include "UI/Menu/TBGuideWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Data/TBCharacterClassData.h"
#include "UI/Menu/TBGuideEntryWidget.h"

namespace
{
	// 스킬 슬롯 번호가 있으면 가이드에서 비워 둔 칸만 HUD 슬롯 정보로 채움
	FTBGuideEntry ResolveSkillSlot(const FTBGuideEntry& Entry, const TArray<FTBSkillUIInfo>& Skills)
	{
		if (Entry.SkillSlotIndex == INDEX_NONE)
		{
			return Entry;
		}
		if (!Skills.IsValidIndex(Entry.SkillSlotIndex))
		{
			UE_LOG(LogTemp, Warning, TEXT("UTBGuideWidget: SkillSlotIndex %d가 Skills 범위 밖 (%s)"), Entry.SkillSlotIndex, *Entry.Title.ToString());
			return Entry;
		}

		const FTBSkillUIInfo& Slot = Skills[Entry.SkillSlotIndex];
		FTBGuideEntry Resolved = Entry;
		if (!Resolved.Icon)
		{
			Resolved.Icon = Slot.Icon;
		}
		
		if (Resolved.Key.IsEmpty() && !Resolved.KeyIcon)
		{
			Resolved.Key = Slot.Key;
			Resolved.KeyIcon = Slot.KeyIcon;
		}
		return Resolved;		
	}
}

void UTBGuideWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	BackButton->OnClicked.AddDynamic(this, &UTBGuideWidget::OnBackButtonClicked);
}

void UTBGuideWidget::Setup(const UTBCharacterClassData* ClassData)
{
	// 직업이 바뀌었을 수 있으니 이전 항목은 매번 비우고 다시 생성
	EntryList->ClearChildren();

	if (!ClassData)
	{
		ClassNameText->SetText(FText::GetEmpty());
		SummaryText->SetText(FText::GetEmpty());
		return;
	}

	ClassNameText->SetText(ClassData->DisplayName);
	SummaryText->SetText(ClassData->GuideSummary);

	// 크기는 WBP에서 정한 값 유지 (bMatchSize 기본 false)
	if (PortraitImage)
	{
		PortraitImage->SetBrushFromTexture(ClassData->Portrait);
	}

	if (!EntryWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("UTBGuideWidget: EntryWidgetClass가 지정되지 않음 (%s)"), *GetName());
		return;
	}

	for (const FTBGuideEntry& Entry : ClassData->GuideEntries)
	{
		UTBGuideEntryWidget* EntryWidget = CreateWidget<UTBGuideEntryWidget>(this, EntryWidgetClass);
		if (!EntryWidget)
		{
			continue;
		}

		EntryWidget->SetEntry(ResolveSkillSlot(Entry, ClassData->Skills));
		EntryList->AddChild(EntryWidget);
	}
}

void UTBGuideWidget::OnBackButtonClicked()
{
	OnBackRequested.Broadcast();
}