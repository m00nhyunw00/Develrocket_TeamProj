#pragma once

#include "CoreMinimal.h"
#include "Shakes/DefaultCameraShakeBase.h"
#include "TBStartBoomCameraShake.generated.h"

// 로비 시작 컷신의 "쾅" 순간 카메라 흔들림 (짧고 강하게 튄 뒤 빠르게 잦아듦)
// 에셋 없이 쓰도록 값은 생성자에 둠. 조절하려면 이 클래스를 부모로 BP를 만들어 덮어쓰면 됨
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBStartBoomCameraShake : public UDefaultCameraShakeBase
{
	GENERATED_BODY()

public:
	UTBStartBoomCameraShake(const FObjectInitializer& ObjectInitializer);
};
