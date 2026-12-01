#include "Framework/TBCapturePoint.h"

#include "Character/Player/TBPlayer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "PCG/CityChargePropBreakVisual.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float OccupancyInterval = 0.1f;
	constexpr float BreakBeforeRewardSeconds = 1.25f;
	constexpr float LightningFlickerRate = 23.0f;
	constexpr int32 BoltSegments = 10;
	const FName LightningColorParameter(TEXT("Color"));

	double GetCaptureServerTime(const UWorld& World)
	{
		const AGameStateBase* State = World.GetGameState();
		return State ? State->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
	}
}

ATBCapturePoint::ATBCapturePoint()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;

	CaptureSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CaptureSphere"));
	SetRootComponent(CaptureSphere);
	CaptureSphere->InitSphereRadius(450.0f);
	CaptureSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CaptureSphere->SetGenerateOverlapEvents(false);
	CaptureSphere->SetCanEverAffectNavigation(false);

	PointMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PointMesh"));
	PointMesh->SetupAttachment(CaptureSphere);
	PointMesh->SetMobility(EComponentMobility::Movable);
	PointMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointMesh->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PointAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	PointMesh->SetStaticMesh(PointAsset.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlinthAsset(
		TEXT("/Game/_Game/Effects/CapturePoint/Fragments/SM_CaptureFragment_Plinth.SM_CaptureFragment_Plinth"));
	RemainingBaseMesh = PlinthAsset.Object;

	LightningOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("LightningOrigin"));
	LightningOrigin->SetupAttachment(PointMesh);
	LightningOrigin->SetRelativeLocation(FVector(0.0, 0.0, 45.0));

	LightningSegments = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LightningSegments"));
	LightningSegments->SetupAttachment(CaptureSphere);
	LightningSegments->SetMobility(EComponentMobility::Movable);
	LightningSegments->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LightningSegments->SetCanEverAffectNavigation(false);
	LightningSegments->SetCastShadow(false);
	LightningSegments->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SegmentAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BoltMaterial(
		TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	LightningSegments->SetStaticMesh(SegmentAsset.Object);
	LightningSegments->SetMaterial(0, BoltMaterial.Object);
}

void ATBCapturePoint::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UMaterialInstanceDynamic* Material = LightningSegments->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(LightningColorParameter, LightningColor * LightningIntensity);
		}
	}

	if (HasAuthority())
	{
		RefreshOccupancy();
		GetWorldTimerManager().SetTimer(OccupancyTimer, this, &ThisClass::RefreshOccupancy, OccupancyInterval, true);
	}
}

void ATBCapturePoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(OccupancyTimer);
	GetWorldTimerManager().ClearTimer(RewardTimer);
	Super::EndPlay(EndPlayReason);
}

void ATBCapturePoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBCapturePoint, LightningTarget);
	DOREPLIFETIME(ATBCapturePoint, ConsumedServerTime);
}

void ATBCapturePoint::RefreshOccupancy()
{
	// Overlap only pawn collision. Meshes that belong to the same pawn count once.
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, CaptureSphere->GetComponentLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(CaptureSphere->GetScaledSphereRadius()));

	ATBPlayer* SinglePlayer = nullptr;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ATBPlayer* Player = Cast<ATBPlayer>(Overlap.GetActor());
		if (!IsValid(Player) || Player == SinglePlayer || Player->IsDead()) continue;
		const APlayerController* Controller = Player->GetController<APlayerController>();
		if (!IsValid(Controller) || Controller->GetPawn() != Player) continue;
		if (SinglePlayer)
		{
			SinglePlayer = nullptr;
			break;
		}
		SinglePlayer = Player;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (LightningTarget != SinglePlayer)
	{
		LightningTarget = SinglePlayer;
		CaptureStartedAt = Now;
		ForceNetUpdate();
	}

	if (SinglePlayer && Now - CaptureStartedAt >= FMath::Max(OccupancyInterval, CaptureDuration))
	{
		if (ATBPlayerState* PlayerState = SinglePlayer->GetPlayerState<ATBPlayerState>(); IsValid(PlayerState) && !PlayerState->IsInactive())
		{
			CompleteCapture(*PlayerState);
		}
	}
}

void ATBCapturePoint::CompleteCapture(ATBPlayerState& PlayerState)
{
	CapturingPlayerState = &PlayerState;
	LightningTarget = nullptr;
	ConsumedServerTime = GetCaptureServerTime(*GetWorld());
	GetWorldTimerManager().ClearTimer(OccupancyTimer);
	OnRep_Consumed();
	ForceNetUpdate();
	GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::AwardCaptureScore, BreakBeforeRewardSeconds, false);
}

void ATBCapturePoint::OnRep_Consumed()
{
	UStaticMesh* FullMesh = PointMesh->GetStaticMesh();
	const bool bKeepBase = RemainingBaseMesh && BreakFragments.Contains(RemainingBaseMesh);
	if (bKeepBase)
	{
		PointMesh->SetStaticMesh(RemainingBaseMesh);
	}
	else
	{
		PointMesh->SetVisibility(false);
	}
	LightningSegments->SetVisibility(false);
	SetActorTickEnabled(false);
	if (GetNetMode() == NM_DedicatedServer || !FullMesh || FullMesh == RemainingBaseMesh.Get()
		|| GetCaptureServerTime(*GetWorld()) - ConsumedServerTime > BreakBeforeRewardSeconds) return;

	if (ACityChargePropBreakVisual* Visual = GetWorld()->SpawnActor<ACityChargePropBreakVisual>(
		ACityChargePropBreakVisual::StaticClass(), PointMesh->GetComponentTransform()))
	{
		TArray<TObjectPtr<UStaticMesh>> FlyingFragments = BreakFragments;
		if (bKeepBase) FlyingFragments.Remove(RemainingBaseMesh);
		Visual->PlayCapturePoint(*FullMesh, FlyingFragments);
	}
}

void ATBCapturePoint::AwardCaptureScore()
{
	ATBPlayerState* PlayerState = CapturingPlayerState.Get();
	const ATBLevelManager* Level = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
	if (IsValid(PlayerState) && !PlayerState->IsInactive() && (!Level || !Level->IsMatchEnded()))
	{
		PlayerState->AddMatchScore(CaptureScore, LightningOrigin->GetComponentLocation());
	}
	if (!RemainingBaseMesh || !BreakFragments.Contains(RemainingBaseMesh)) Destroy();
}

void ATBCapturePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (ConsumedServerTime < 0.0 && IsValid(LightningTarget) && !LightningTarget->IsDead())
	{
		UpdateLightning(LightningOrigin->GetComponentLocation(), LightningTarget->GetActorLocation() + FVector(0.0, 0.0, 35.0));
	}
	else if (LightningSegments->IsVisible())
	{
		LightningSegments->SetVisibility(false);
	}
}

void ATBCapturePoint::UpdateLightning(const FVector& Start, const FVector& End)
{
	const FVector Direction = End - Start;
	const double Distance = Direction.Size();
	if (Distance < 1.0 || !LightningSegments->GetStaticMesh())
	{
		LightningSegments->SetVisibility(false);
		return;
	}

	const FVector Axis = Direction / Distance;
	FVector Side;
	FVector Up;
	Axis.FindBestAxisVectors(Side, Up);
	const double Spread = FMath::Clamp(Distance * 0.07, 4.0, 36.0);
	const int32 FlickerFrame = FMath::FloorToInt(GetWorld()->GetTimeSeconds() * LightningFlickerRate);
	FRandomStream Random(FlickerFrame ^ GetTypeHash(GetActorLocation()));

	TArray<FTransform> Segments;
	Segments.Reserve(BoltSegments + 4);
	const FVector CylinderExtent = LightningSegments->GetStaticMesh()->GetBounds().BoxExtent;
	auto AddSegment = [&Segments, &CylinderExtent](const FVector& From, const FVector& To, double Radius)
	{
		const FVector Segment = To - From;
		const double HalfLength = Segment.Size() * 0.5 + Radius * 0.4;
		Segments.Emplace(FQuat::FindBetweenNormals(FVector::UpVector, Segment.GetSafeNormal()),
			(From + To) * 0.5, FVector(Radius / CylinderExtent.X, Radius / CylinderExtent.Y, HalfLength / CylinderExtent.Z));
	};

	FVector Previous = Start;
	const double CoreRadius = Random.FRandRange(1.2f, 2.1f);
	for (int32 Index = 1; Index <= BoltSegments; ++Index)
	{
		const double Alpha = static_cast<double>(Index) / BoltSegments;
		const double Envelope = FMath::Sin(Alpha * UE_PI);
		const FVector Offset = Side * Random.FRandRange(-1.0f, 1.0f) + Up * Random.FRandRange(-1.0f, 1.0f);
		const FVector Point = Index == BoltSegments ? End : FMath::Lerp(Start, End, Alpha) + Offset * (Spread * Envelope);
		AddSegment(Previous, Point, CoreRadius);
		Previous = Point;

		if (Index == 3 || Index == 6)
		{
			const FVector Fork = Point + Axis * (Spread * 0.5) + Offset * Spread;
			const FVector Tip = Fork + Axis * Spread + Up * (Index == 3 ? Spread * 0.4 : -Spread * 0.4);
			AddSegment(Point, Fork, CoreRadius * 0.55);
			AddSegment(Fork, Tip, CoreRadius * 0.3);
		}
	}

	if (LightningSegments->GetInstanceCount() == Segments.Num())
	{
		LightningSegments->BatchUpdateInstancesTransforms(0, Segments, true, true, true);
	}
	else
	{
		LightningSegments->ClearInstances();
		LightningSegments->AddInstances(Segments, false, true, false);
	}
	LightningSegments->SetVisibility(true);
}
