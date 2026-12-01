#include "UI/HUD/TBSkillBarWidget.h"
#include "UI/HUD/TBSkillSlotWidget.h"
#include "Data/TBSkillUIInfo.h"
#include "Components/PanelWidget.h"
#include "Components/HorizontalBoxSlot.h"

void UTBSkillBarWidget::SetSkills(const TArray<FTBSkillUIInfo>& Skills)
{
	if (!SlotContainer || !SlotClass)
	{
		return;
	}

	SlotContainer->ClearChildren();
	SkillSlots.Reset();

	for (const FTBSkillUIInfo& Skill : Skills)
	{
		UTBSkillSlotWidget* NewSlot = CreateWidget<UTBSkillSlotWidget>(this, SlotClass);
		if (!NewSlot)
		{
			continue;
		}

		NewSlot->SetIcon(Skill.Icon);
		NewSlot->SetKey(Skill.Key);
		NewSlot->SetKeyIcon(Skill.KeyIcon);

		if (UHorizontalBoxSlot* BoxSlot = Cast<UHorizontalBoxSlot>(SlotContainer->AddChild(NewSlot)))
		{
			BoxSlot->SetPadding(SlotPadding);
		}
		SkillSlots.Add(NewSlot);
	}
}

void UTBSkillBarWidget::SetSkill(int32 Index, UTexture2D* Icon, const FText& Key)
{
	UTBSkillSlotWidget* SkillSlot = GetSlot(Index);
	if (!SkillSlot)
	{
		return;
	}
	SkillSlot->SetIcon(Icon);
	SkillSlot->SetKey(Key);
}

void UTBSkillBarWidget::SetSkillCooldownRemaining(int32 Index, float RemainingSeconds)
{
	UTBSkillSlotWidget* SkillSlot = GetSlot(Index);
	if (!SkillSlot)
	{
		return;
	}
	SkillSlot->SetCooldownRemaining(RemainingSeconds);
}

void UTBSkillBarWidget::SetSkillActive(int32 Index, bool bActive)
{
	if (UTBSkillSlotWidget* SkillSlot = GetSlot(Index))
	{
		SkillSlot->SetActiveBurning(bActive);
	}
}

UTBSkillSlotWidget* UTBSkillBarWidget::GetSlot(int32 Index) const
{
	return SkillSlots.IsValidIndex(Index) ? SkillSlots[Index].Get() : nullptr;
}