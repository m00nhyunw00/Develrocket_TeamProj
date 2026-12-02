#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBMenuWidget.generated.h"

class UTBButtonSoundStyle;

// 메뉴 위젯 공통 부모: 버튼 소리 스타일을 자기 버튼들에 적용
// 기본값은 DA_ButtonSounds_Default, WBP별로 다른 스타일 지정 가능
UCLASS(Abstract)
class DEVELROCKET_TEAMPROJ_API UTBMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTBMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<UTBButtonSoundStyle> ButtonSoundStyle;
};
