#include "Projectiles/TBDemonBurstProjectile.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ATBDemonBurstProjectile::ATBDemonBurstProjectile()
{
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ProjectileMesh->SetStaticMesh(Sphere.Object);
	ProjectileMesh->SetHiddenInGame(true);
	ProjectileMesh->SetCastShadow(false);
	ProjectileMesh->SetCanEverAffectNavigation(false);
	ProjectileMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	LifeSeconds = 4.f;

	// BP 없이 클래스로 바로 생성되는 투사체라 사운드 기본값을 여기서 지정
	static const ConstructorHelpers::FObjectFinder<USoundBase> FlightSoundAsset(
		TEXT("/Game/_Game/Audio/SFX/Monster/gregorquendel-designed-fire-winds-swoosh-04-116788_Loop"));
	static const ConstructorHelpers::FObjectFinder<USoundBase> ImpactSoundAsset(
		TEXT("/Game/_Game/Audio/SFX/Monster/universfield-epic-cinematic-explosion-454857"));
	FlightLoopSound = FlightSoundAsset.Object;
	ImpactSound = ImpactSoundAsset.Object;
	SetNetUpdateFrequency(45.f);
	SetMinNetUpdateFrequency(20.f);

	FlightVisual = CreateDefaultSubobject<UNiagaraComponent>(TEXT("FlightVisual"));
	FlightVisual->SetupAttachment(ProjectileMesh);
	FlightVisual->SetAbsolute(false, false, true);
	FlightVisual->SetAutoActivate(false);
}

bool ATBDemonBurstProjectile::ConfigureFlight(float Speed, UNiagaraSystem* Effect)
{
	if (!HasAuthority() || HasLaunched() || !FMath::IsFinite(Speed) || Speed <= 0.f || !SetFlightDiameter(42.f)) return false;

	ProjectileMovement->InitialSpeed = Speed;
	ProjectileMovement->MaxSpeed = Speed;
	FlightEffect = Effect;
	OnRep_FlightEffect();
	return true;
}

void ATBDemonBurstProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBDemonBurstProjectile, FlightEffect);
}

void ATBDemonBurstProjectile::OnRep_FlightEffect()
{
	if (GetNetMode() == NM_DedicatedServer || !FlightEffect) return;
	FlightVisual->SetAsset(FlightEffect);
	FlightVisual->Activate(true);
}
