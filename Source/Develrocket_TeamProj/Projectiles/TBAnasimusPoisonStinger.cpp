#include "Projectiles/TBAnasimusPoisonStinger.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

ATBAnasimusPoisonStinger::ATBAnasimusPoisonStinger()
{
    static const ConstructorHelpers::FObjectFinder<UStaticMesh> Stinger(
        TEXT("/Game/_Assets/Particles/Anasimus/SM_AN_PoisonStinger.SM_AN_PoisonStinger"));
    static const ConstructorHelpers::FObjectFinder<UStaticMesh> Trail(
        TEXT("/Game/_Assets/Particles/Anasimus/SM_AN_PoisonTrail.SM_AN_PoisonTrail"));

    ProjectileMesh->SetStaticMesh(Stinger.Object);
    ProjectileMesh->SetCastShadow(false);
    ProjectileMovement->InitialSpeed = 1550.f;
    ProjectileMovement->MaxSpeed = 1550.f;
    LifeSeconds = 1.4f;
    SetNetUpdateFrequency(60.f);
    SetMinNetUpdateFrequency(30.f);

    TrailMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PoisonTrail"));
    TrailMesh->SetupAttachment(ProjectileMesh);
    TrailMesh->SetStaticMesh(Trail.Object);
    TrailMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
    TrailMesh->SetGenerateOverlapEvents(false);
    TrailMesh->SetCanEverAffectNavigation(false);
    TrailMesh->SetCastShadow(false);
}
