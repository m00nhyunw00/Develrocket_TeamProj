#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHitMarkerWidget.generated.h"

class USoundBase;

class UImage;
class UWidgetAnimation;
UCLASS()

class DEVELROCKET_TEAMPROJ_API UTBHitMarkerWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	void SetShowHitMarker(bool bIsKill);
	
protected:
	//타격 피드백을 위한 값
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> HitMarker;
	UPROPERTY(Transient, meta=(BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> HitMarkerAnim;
	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor HitColor = FLinearColor(0.85f, 0.05f, 0.05f, 1.f);   // 명중 시 붉은색
	UPROPERTY(EditDefaultsOnly, Category="UI")
	FLinearColor KillColor = FLinearColor(0.7f, 0.13f, 0.23f, 1.f);

	// 명중·처치 확인음 (WBP에서 지정)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> KillSound;
};