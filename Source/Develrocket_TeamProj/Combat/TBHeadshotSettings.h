#pragma once

#include "CoreMinimal.h"
#include "TBHeadshotSettings.generated.h"

struct FHitResult;

// 히트스캔·투사체 어빌리티에서 공유하는 헤드샷 설정
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBHeadshotSettings
{
	GENERATED_BODY()

	// 이번 공격의 헤드샷 허용 여부
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Headshot")
	bool bCanHeadshot = false;

	// 머리 명중 시 기본 피해량에 적용할 배율
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Headshot", meta = (ClampMin = "1.0", EditCondition = "bCanHeadshot"))
	float HeadshotMultiplier = 2.0f;
};

namespace TBHeadshot
{
	// 플레이어의 유효한 머리 명중에만 배율 적용
	DEVELROCKET_TEAMPROJ_API float CalculateDamage(float BaseDamage, const FHitResult& HitResult, const FTBHeadshotSettings& Settings);
}
