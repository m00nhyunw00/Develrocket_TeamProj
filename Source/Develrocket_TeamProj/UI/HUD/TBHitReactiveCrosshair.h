#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TBHitReactiveCrosshair.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UTBHitReactiveCrosshair : public UInterface
{
	GENERATED_BODY()
};

// 명중 피드백을 직접 표시하는 직업별 조준선 (HUD 위젯이 구체 클래스를 모르고 호출하기 위한 통로)
class DEVELROCKET_TEAMPROJ_API ITBHitReactiveCrosshair
{
	GENERATED_BODY()

public:
	// HitIndex: 근접 몇 번째 타 (0 = 구분 없음), true를 반환하면 공통 HitMarker 표시 생략
	virtual bool OnAttackHit(uint8 HitIndex, bool bKilled) = 0;
};
