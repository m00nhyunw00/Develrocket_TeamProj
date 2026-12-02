#pragma once

#include "GameplayEffect.h"
#include "TBGameplayEffect_TimedInvulnerable.generated.h"

// 시간제 무적 (매치 시작·부활). 시간은 적용하는 쪽이 SetByCaller(Data.Duration)로 지정
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGameplayEffect_TimedInvulnerable : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTBGameplayEffect_TimedInvulnerable();
};
