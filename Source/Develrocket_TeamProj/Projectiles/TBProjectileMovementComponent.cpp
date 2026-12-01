#include "Projectiles/TBProjectileMovementComponent.h"

#include "Projectiles/TBProjectile.h"

bool UTBProjectileMovementComponent::MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep, FHitResult* OutHit, ETeleportType Teleport)
{
    ATBProjectile* Projectile = Cast<ATBProjectile>(GetOwner());
    if (bSweep && Teleport == ETeleportType::None && Projectile
        && Projectile->ResolveSeparatedSweep(ConstrainDirectionToPlane(Delta), NewRotation, OutHit))
    {
        return true;
    }

    return Super::MoveUpdatedComponentImpl(Delta, NewRotation, bSweep, OutHit, Teleport);
}
