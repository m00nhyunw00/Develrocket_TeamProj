#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBSkillSlotWidget.generated.h"

class UTexture2D;
class UImage;
class UTextBlock;
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBSkillSlotWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void SetIcon(UTexture2D* Icon);
	void SetKey(const FText& Key);
	void SetKeyIcon(UTexture2D* Icon);   // 지정하면 키 글자를 숨기고 이미지로 표시, nullptr면 글자 표시
	void SetCooldownRemaining(float RemainingSeconds);
	
protected:
	virtual void NativeConstruct() override;
	virtual void UpdateReadyVisual(bool bReady);
	
	// 화면 부품
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> SkillFrame;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> SkillIcon;
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> CooldownText;
	UPROPERTY(EditAnywhere, meta=(BindWidget))
	TObjectPtr<UTextBlock> KeyText;
	// 키를 이미지로 표시할 때 사용 (KeyText와 같은 자리)
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> KeyIcon;
	
	// 프레임 텍스처
	UPROPERTY(EditDefaultsOnly, Category="UI")
	TObjectPtr<UTexture2D> CooldownFrame;
	UPROPERTY(EditDefaultsOnly, Category="UI")
	TObjectPtr<UTexture2D> ReadyFrame;
	
	int32 DisplayedCooldownSeconds = 0;
	
};
