#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBSkillBarWidget.generated.h"

class UTexture2D;
class UPanelWidget;
class UTBSkillSlotWidget;
struct FTBSkillUIInfo;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBSkillBarWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	// 직업 스킬 목록 개수만큼 슬롯을 새로 만든다
	void SetSkills(const TArray<FTBSkillUIInfo>& Skills);

	void SetSkill(int32 Index, UTexture2D* Icon, const FText& Key);
	void SetSkillCooldownRemaining(int32 Index, float RemainingSeconds);
	void SetSkillActive(int32 Index, bool bActive);
	int32 GetSkillCount() const { return SkillSlots.Num(); }
	
protected:
	// 슬롯이 들어갈 칸
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UPanelWidget> SlotContainer;

	// 만들 슬롯 위젯 
	UPROPERTY(EditDefaultsOnly, Category="UI")
	TSubclassOf<UTBSkillSlotWidget> SlotClass;

	// 슬롯 사이 간격
	UPROPERTY(EditDefaultsOnly, Category="UI")
	FMargin SlotPadding = FMargin(8.f, 0.f);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTBSkillSlotWidget>> SkillSlots;

	UTBSkillSlotWidget* GetSlot(int32 Index) const;
};