#pragma once

#include "CoreMinimal.h"

class ATBCharacterBase;
struct FHitResult;

namespace TBImpact
{
    // 피해 적용에 성공한 검격의 표면 정보를 보완한 뒤 서버에서 순간 Cue 실행
    DEVELROCKET_TEAMPROJ_API void ExecuteSlash(ATBCharacterBase* Attacker, const FHitResult& HitResult, const FVector& SlashDirection);
}
