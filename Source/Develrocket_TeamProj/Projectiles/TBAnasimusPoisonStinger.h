#pragma once

#include "Projectiles/TBProjectile.h"
#include "TBAnasimusPoisonStinger.generated.h"

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API ATBAnasimusPoisonStinger : public ATBProjectile
{
    GENERATED_BODY()

public:
    ATBAnasimusPoisonStinger();

private:
    UPROPERTY(VisibleAnywhere, Category = "Projectile")
    TObjectPtr<UStaticMeshComponent> TrailMesh;
};
