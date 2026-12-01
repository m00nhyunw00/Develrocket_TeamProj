#pragma once

#include "CoreMinimal.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "TBProjectileMovementComponent.generated.h"

// 모든 이동 서브스텝에서 실제 메시 형상으로 외곽 피해 후보 검사
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBProjectileMovementComponent : public UProjectileMovementComponent
{
    GENERATED_BODY()

protected:
    virtual bool MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep, FHitResult* OutHit = nullptr, ETeleportType Teleport = ETeleportType::None) override;
};
