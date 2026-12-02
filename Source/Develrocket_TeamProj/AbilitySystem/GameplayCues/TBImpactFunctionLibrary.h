#pragma once

#include "CoreMinimal.h"

class ATBCharacterBase;
struct FHitResult;

namespace TBImpact
{
    // 피해 적용에 성공한 검격의 표면 정보를 보완한 뒤 서버에서 순간 Cue 실행
    DEVELROCKET_TEAMPROJ_API void ExecuteSlash(ATBCharacterBase* Attacker, const FHitResult& HitResult, const FVector& SlashDirection);

    // 벽·바닥 명중의 표면을 보완한 뒤 피해 처리 없이 배경 검격 Cue 실행
    DEVELROCKET_TEAMPROJ_API void ExecuteWorldSlash(ATBCharacterBase* Attacker, const FHitResult& HitResult, const FVector& SlashDirection);
}
