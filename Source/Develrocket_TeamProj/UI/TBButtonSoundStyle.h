#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sound/SlateSound.h"
#include "TBButtonSoundStyle.generated.h"

class UUserWidget;

// 버튼 hover·click 소리 스타일 (CommonUI 버튼 스타일 에셋의 소리 부분과 같은 역할)
// 메뉴 위젯(UTBMenuWidget)이 지정된 스타일을 자기 버튼들에 적용
UCLASS(BlueprintType)
class DEVELROCKET_TEAMPROJ_API UTBButtonSoundStyle : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	FSlateSound HoveredSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	FSlateSound PressedSound;

	// 위젯 안의 모든 UButton에 적용, 버튼 스타일에 소리가 이미 있으면 그 버튼은 유지
	void ApplyTo(UUserWidget& Widget) const;
};
