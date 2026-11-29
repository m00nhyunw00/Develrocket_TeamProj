#pragma once

#include "CoreMinimal.h"
#include "TBImpactTypes.generated.h"

// 공격자가 선택하는 피격 연출 방식
UENUM(BlueprintType)
enum class ETBImpactType : uint8
{
    Bullet,
    Slash
};

// 피격 대상이 선택하는 혈액 종류
UENUM(BlueprintType)
enum class ETBImpactBloodType : uint8
{
    Red,
    Green
};
