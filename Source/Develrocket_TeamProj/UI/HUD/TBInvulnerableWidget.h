#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBInvulnerableWidget.generated.h"

class UImage;
class UTextBlock;

// 시간제 무적 중 표시하는 보호막 아이콘
// - IconImage의 Brush에 M_UI_InvulnerableWipe(스칼라 파라미터 "Remaining") 지정
// - 시간이 지날수록 위에서부터 흑백으로 바뀌고, 남은 부분만 하늘색으로 유지
// - 숫자는 받아서 그리기만 함 (ASC·태그는 HUD가 담당)
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBInvulnerableWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Remaining <= 0이면 숨김
	void SetRemaining(float Remaining, float Duration);

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> IconImage;

	// 남은 초 표시 (없어도 동작)
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RemainingText;

	// 머티리얼에서 남은 비율(1 → 0)을 받는 스칼라 파라미터 이름
	UPROPERTY(EditDefaultsOnly, Category = "Invulnerable")
	FName RemainingParameterName = TEXT("Remaining");
};
