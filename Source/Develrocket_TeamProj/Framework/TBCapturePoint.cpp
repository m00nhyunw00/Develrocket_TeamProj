#include "Framework/TBCapturePoint.h"

#include "Character/Player/TBPlayer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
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
	constexpr double BeaconRetractionSeconds = 1.0;
	static_assert(BeaconRetractionSeconds < BreakBeforeRewardSeconds);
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
	CaptureSphere->InitSphereRadius(1000.0f);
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

	RangeRing = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RangeRing"));
	RangeRing->SetupAttachment(CaptureSphere);
	RangeRing->SetMobility(EComponentMobility::Movable);
	RangeRing->SetStaticMesh(SegmentAsset.Object);
	RangeRing->SetMaterial(0, BoltMaterial.Object);
	RangeRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RangeRing->SetCanEverAffectNavigation(false);
	RangeRing->SetCastShadow(false);

	CityBeacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CityBeacon"));
	CityBeacon->SetupAttachment(CaptureSphere);
	CityBeacon->SetMobility(EComponentMobility::Movable);
	CityBeacon->SetStaticMesh(SegmentAsset.Object);
	CityBeacon->SetMaterial(0, BoltMaterial.Object);
	CityBeacon->SetRelativeLocation(FVector(0.0, 0.0, 5300.0));
	CityBeacon->SetRelativeScale3D(FVector(0.25, 0.25, 300.0));
	CityBeacon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CityBeacon->SetCanEverAffectNavigation(false);
	CityBeacon->SetCastShadow(false);
	CityBeacon->SetVisibility(false);
	CityBeacon->bAllowCullDistanceVolume = false;
	CityBeacon->bAffectDynamicIndirectLighting = false;
}

void ATBCapturePoint::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UStaticMesh* RingMesh = RangeRing->GetStaticMesh())
		{
			constexpr int32 SegmentCount = 128;
			const double Radius = CaptureSphere->GetUnscaledSphereRadius();
			const FVector Extent = RingMesh->GetBounds().BoxExtent;
			for (int32 Index = 0; Index < SegmentCount; ++Index)
			{
				const double Angle = 2.0 * PI * Index / SegmentCount;
				const double NextAngle = 2.0 * PI * (Index + 1) / SegmentCount;
				const FVector Start(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 5.0);
				const FVector End(Radius * FMath::Cos(NextAngle), Radius * FMath::Sin(NextAngle), 5.0);
				const FVector Direction = End - Start;
				RangeRing->AddInstance(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Direction.GetSafeNormal()),
					(Start + End) * 0.5, FVector(5.0 / Extent.X, 5.0 / Extent.Y, Direction.Size() * 0.5 / Extent.Z)));
			}
		}
		if (UMaterialInstanceDynamic* Material = RangeRing->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(LightningColorParameter, LightningColor * LightningIntensity);
		}
		if (UMaterialInstanceDynamic* Material = LightningSegments->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(LightningColorParameter, LightningColor * LightningIntensity);
		}
		OnRep_CityBeacon();
	}

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(OccupancyTimer, this, &ThisClass::RefreshOccupancy, OccupancyInterval, true);
		RefreshOccupancy();
	}
}

bool ATBCapturePoint::IsPlayerInRange(const ATBPlayer& Player) const
{
	const UCapsuleComponent* Capsule = Player.GetCapsuleComponent();
	if (IsConsumed() || !IsValid(Capsule) || !Capsule->IsQueryCollisionEnabled()) return false;
	FVector Closest;
	float DistanceSquared = 0.0f;
	return Capsule->GetSquaredDistanceToCollision(CaptureSphere->GetComponentLocation(), DistanceSquared, Closest)
		&& DistanceSquared <= FMath::Square(CaptureSphere->GetScaledSphereRadius());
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
	DOREPLIFETIME(ATBCapturePoint, bCityBeaconEnabled);
}

void ATBCapturePoint::EnableCityBeacon()
{
	bAlwaysRelevant = true;
	bCityBeaconEnabled = true;
}

void ATBCapturePoint::SetCityNight(bool bIsNight)
{
	if (!HasAuthority() || IsConsumed() || bBreakWhenVacant == bIsNight) return;
	bBreakWhenVacant = bIsNight;
	if (bIsNight) RefreshOccupancy();
}

void ATBCapturePoint::OnRep_CityBeacon()
{
	if (!bCityBeaconEnabled || GetNetMode() == NM_DedicatedServer) return;
	if (IsConsumed() && GetCaptureServerTime(*GetWorld()) - ConsumedServerTime >= BeaconRetractionSeconds) return;
	if (!CityBeacon->IsVisible())
	{
		if (UMaterialInstanceDynamic* Material = CityBeacon->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(LightningColorParameter, FLinearColor(16.0f, 0.12f, 0.2f));
		}
		CityBeacon->SetVisibility(true);
	}
	if (IsConsumed()) SetActorTickEnabled(true);
}

ATBPlayer* ATBCapturePoint::FindOccupyingPlayer(bool& bContested) const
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
			bContested = true;
			return nullptr;
		}
		SinglePlayer = Player;
	}
	return SinglePlayer;
}

void ATBCapturePoint::RefreshOccupancy()
{
	bool bContested = false;
	ATBPlayer* SinglePlayer = FindOccupyingPlayer(bContested);
	if (bBreakWhenVacant && !SinglePlayer && !bContested)
	{
		Consume(nullptr);
		return;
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
			Consume(PlayerState);
		}
	}
}

void ATBCapturePoint::Consume(ATBPlayerState* PlayerState)
{
	CapturingPlayerState = PlayerState;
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
	PointMesh->SetVisibility(false);
	RangeRing->SetVisibility(false);
	LightningSegments->SetVisibility(false);
	const double BreakAge = GetCaptureServerTime(*GetWorld()) - ConsumedServerTime;
	const bool bRetractBeacon = bCityBeaconEnabled && GetNetMode() != NM_DedicatedServer && BreakAge < BeaconRetractionSeconds;
	if (bRetractBeacon) OnRep_CityBeacon();
	else CityBeacon->SetVisibility(false);
	SetActorTickEnabled(bRetractBeacon);
	if (GetNetMode() == NM_DedicatedServer || !FullMesh
		|| BreakAge > BreakBeforeRewardSeconds) return;

	if (ACityChargePropBreakVisual* Visual = GetWorld()->SpawnActor<ACityChargePropBreakVisual>(
		ACityChargePropBreakVisual::StaticClass(), PointMesh->GetComponentTransform()))
	{
		Visual->PlayCapturePoint(*FullMesh, BreakFragments, RemainingBaseMesh);
	}
}

void ATBCapturePoint::AwardCaptureScore()
{
	if (ATBPlayerState* PlayerState = CapturingPlayerState.Get(); IsValid(PlayerState) && !PlayerState->IsInactive())
	{
		const ATBLevelManager* Level = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
		if (!Level || !Level->IsMatchEnded())
		{
			PlayerState->AddMatchScore(CaptureScore, LightningOrigin->GetComponentLocation());
		}
	}
	Destroy();
}

void ATBCapturePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsConsumed())
	{
		const double BreakAge = GetCaptureServerTime(*GetWorld()) - ConsumedServerTime;
		if (BreakAge >= BeaconRetractionSeconds || !CityBeacon->GetStaticMesh())
		{
			CityBeacon->SetVisibility(false);
			SetActorTickEnabled(false);
			return;
		}

		const UStaticMeshComponent* BeaconTemplate = CastChecked<UStaticMeshComponent>(CityBeacon->GetArchetype());
		const FTransform& RestPose = BeaconTemplate->GetRelativeTransform();
		const double Alpha = FMath::Clamp(BreakAge / BeaconRetractionSeconds, 0.0, 1.0);
		FVector Scale = RestPose.GetScale3D();
		Scale.Z *= FMath::InterpEaseInOut(1.0, 0.0, Alpha, 2.0);
		const double Bottom = CityBeacon->GetStaticMesh()->GetBoundingBox().Min.Z;
		const FVector Offset = RestPose.GetRotation().RotateVector(FVector(0.0, 0.0, Bottom * (RestPose.GetScale3D().Z - Scale.Z)));
		CityBeacon->SetRelativeTransform(FTransform(RestPose.GetRotation(), RestPose.GetLocation() + Offset, Scale));
		return;
	}

	if (IsValid(LightningTarget) && !LightningTarget->IsDead())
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
