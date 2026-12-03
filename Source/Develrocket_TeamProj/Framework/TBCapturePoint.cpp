#include "Framework/TBCapturePoint.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"

#include "Character/Player/TBPlayer.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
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
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float OccupancyInterval = 0.1f;
	constexpr float BreakBeforeRewardSeconds = 1.25f;
	constexpr double BeaconRetractionSeconds = 1.0;
	constexpr double CaptureGlowSeconds = 0.8;
	constexpr float CaptureGlowStrength = 6.0f;
	static_assert(BeaconRetractionSeconds < BreakBeforeRewardSeconds);
	const FName LightningColorParameter(TEXT("Color"));
	const FName BeamEndParameter(TEXT("User.Beam End"));
	const FName EmissiveStrengthParameter(TEXT("EmissiveStrength"));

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
		TEXT("/Game/_Assets/Particles/CapturePoint/Fragments/SM_CaptureFragment_Plinth.SM_CaptureFragment_Plinth"));
	RemainingBaseMesh = PlinthAsset.Object;

	LightningOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("LightningOrigin"));
	LightningOrigin->SetupAttachment(PointMesh);
	LightningOrigin->SetRelativeLocation(FVector(0.0, 0.0, 45.0));

	CaptureLaser = CreateDefaultSubobject<UNiagaraComponent>(TEXT("CaptureLaser"));
	CaptureLaser->SetupAttachment(LightningOrigin);
	CaptureLaser->SetAutoActivate(false);
	CaptureLaser->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LaserAsset(
		TEXT("/Game/_Assets/_Original/LaserFX_BP/Niagara/NormalType/NS_Laser_evel_2.NS_Laser_evel_2"));
	CaptureLaser->SetAsset(LaserAsset.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SegmentAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BoltMaterial(
		TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));

	RangeDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("RangeDecal"));
	RangeDecal->SetupAttachment(CaptureSphere);
	RangeDecal->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
	RangeDecal->SetMobility(EComponentMobility::Movable);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RangeMaterial(
		TEXT("/Game/_Assets/Particles/CapturePoint/M_CaptureRangeRing.M_CaptureRangeRing"));
	RangeDecal->SetDecalMaterial(RangeMaterial.Object);
	RangeDecal->SetFadeScreenSize(0.0f);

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
	TRACE_CPUPROFILER_EVENT_SCOPE(CapturePoint_BeginPlay);
	Super::BeginPlay();

	if (GetNetMode() != NM_DedicatedServer)
	{
		const float Radius = CaptureSphere->GetUnscaledSphereRadius() / 0.975f;
		RangeDecal->DecalSize = FVector(400.0, Radius, Radius);
		RangeDecal->MarkRenderStateDirty();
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
	const FVector Center = CaptureSphere->GetComponentLocation();
	const double Radius = CaptureSphere->GetScaledSphereRadius();
	if (Capsule->Bounds.GetBox().ComputeSquaredDistanceToPoint(Center) > FMath::Square(Radius)) return false;
	FVector Closest;
	float DistanceSquared = 0.0f;
	return Capsule->GetSquaredDistanceToCollision(Center, DistanceSquared, Closest)
		&& DistanceSquared <= FMath::Square(Radius);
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
	DOREPLIFETIME(ATBCapturePoint, CompletionState);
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
	TRACE_CPUPROFILER_EVENT_SCOPE(CapturePoint_InitBeacon);
	if (!bCityBeaconEnabled || GetNetMode() == NM_DedicatedServer) return;
	if (IsConsumed() && GetCaptureServerTime(*GetWorld()) - CompletionState.ServerTime >= BeaconRetractionSeconds) return;
	if (!CityBeacon->IsVisible())
	{
		if (UMaterialInstanceDynamic* Material = CityBeacon->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(LightningColorParameter, FLinearColor(16.0f, 0.12f, 0.2f));
		}
		CityBeacon->SetVisibility(true);
		UGameplayStatics::PlaySoundAtLocation(this, BeaconSound, CityBeacon->GetComponentLocation());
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
	CompletionState.ServerTime = GetCaptureServerTime(*GetWorld());
	CompletionState.bCaptured = IsValid(PlayerState);
	CompletionState.bHadBeacon = bCityBeaconEnabled;
	GetWorldTimerManager().ClearTimer(OccupancyTimer);
	OnRep_Consumed();
	ForceNetUpdate();
	const float CaptureLeadTime = CompletionState.bCaptured
		? (bCityBeaconEnabled ? BeaconRetractionSeconds : 0.0) + CaptureGlowSeconds : 0.0;
	GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::AwardCaptureScore,
		CaptureLeadTime + BreakBeforeRewardSeconds, false);
}

void ATBCapturePoint::OnRep_Consumed()
{
	if (!IsConsumed() || GetNetMode() == NM_DedicatedServer) return;
	RangeDecal->SetVisibility(false);
	CaptureLaser->DeactivateImmediate();
	CaptureLaser->SetVisibility(false);
	SetChannelSoundActive(false);

	// 점령 성공 순간 (늦게 들어와 이미 끝난 점령을 받은 경우는 제외)
	constexpr double CompleteSoundMaxAge = 1.0;
	if (CompletionState.bCaptured
		&& GetCaptureServerTime(*GetWorld()) - CompletionState.ServerTime <= CompleteSoundMaxAge)
	{
		UGameplayStatics::PlaySoundAtLocation(this, CompleteSound, GetActorLocation());
	}
	if (CompletionState.bHadBeacon) OnRep_CityBeacon();
	SetActorTickEnabled(true);
	UpdateCompletionVisual();
}

void ATBCapturePoint::StartBreakVisual(double BreakAge)
{
	if (bBreakVisualStarted) return;
	bBreakVisualStarted = true;
	UStaticMesh* FullMesh = PointMesh->GetStaticMesh();
	PointMesh->SetVisibility(false);
	if (!FullMesh || BreakAge > BreakBeforeRewardSeconds) return;

	if (ACityChargePropBreakVisual* Visual = GetWorld()->SpawnActor<ACityChargePropBreakVisual>(
		ACityChargePropBreakVisual::StaticClass(), PointMesh->GetComponentTransform()))
	{
		Visual->PlayCapturePoint(*FullMesh, BreakFragments, RemainingBaseMesh);
	}
}

void ATBCapturePoint::UpdateCompletionVisual()
{
	const double Age = FMath::Max(0.0, GetCaptureServerTime(*GetWorld()) - CompletionState.ServerTime);
	if (CompletionState.bHadBeacon && Age < BeaconRetractionSeconds && CityBeacon->GetStaticMesh())
	{
		const UStaticMeshComponent* BeaconTemplate = CastChecked<UStaticMeshComponent>(CityBeacon->GetArchetype());
		const FTransform& RestPose = BeaconTemplate->GetRelativeTransform();
		FVector Scale = RestPose.GetScale3D();
		Scale.Z *= FMath::InterpEaseInOut(1.0, 0.0, Age / BeaconRetractionSeconds, 2.0);
		const double Bottom = CityBeacon->GetStaticMesh()->GetBoundingBox().Min.Z;
		const FVector Offset = RestPose.GetRotation().RotateVector(FVector(0.0, 0.0, Bottom * (RestPose.GetScale3D().Z - Scale.Z)));
		CityBeacon->SetRelativeTransform(FTransform(RestPose.GetRotation(), RestPose.GetLocation() + Offset, Scale));
	}
	else CityBeacon->SetVisibility(false);

	const double GlowStart = CompletionState.bCaptured && CompletionState.bHadBeacon ? BeaconRetractionSeconds : 0.0;
	const double BreakStart = CompletionState.bCaptured ? GlowStart + CaptureGlowSeconds : 0.0;
	if (CompletionState.bCaptured && Age >= GlowStart && Age < BreakStart)
	{
		if (GlowMaterials.IsEmpty())
		{
			for (int32 Index = 0; Index < PointMesh->GetNumMaterials(); ++Index)
			{
				UMaterialInterface* Material = PointMesh->GetMaterial(Index);
				float BaseStrength = 0.0f;
				if (Material && Material->GetScalarParameterValue(FMaterialParameterInfo(EmissiveStrengthParameter), BaseStrength))
				{
					if (UMaterialInstanceDynamic* Instance = PointMesh->CreateDynamicMaterialInstance(Index))
					{
						GlowMaterials.Add(Instance);
						BaseEmissiveStrengths.Add(BaseStrength);
					}
				}
			}
		}
		const float Alpha = FMath::Clamp((Age - GlowStart) / CaptureGlowSeconds, 0.0, 1.0);
		for (int32 Index = 0; Index < GlowMaterials.Num(); ++Index)
		{
			GlowMaterials[Index]->SetScalarParameterValue(EmissiveStrengthParameter,
				BaseEmissiveStrengths[Index] + CaptureGlowStrength * Alpha);
		}
	}
	if (Age >= BreakStart) StartBreakVisual(Age - BreakStart);
	if (bBreakVisualStarted && (!CompletionState.bHadBeacon || Age >= BeaconRetractionSeconds)) SetActorTickEnabled(false);
}

void ATBCapturePoint::AwardCaptureScore()
{
	if (ATBPlayerState* PlayerState = CapturingPlayerState.Get(); IsValid(PlayerState) && !PlayerState->IsInactive())
	{
		const ATBLevelManager* Level = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
		if (!Level || !Level->IsMatchEnded())
		{
			PlayerState->QueueScoreReward(TEXT("CapturePoint"), LightningOrigin->GetComponentLocation());
		}
	}
	Destroy();
}

void ATBCapturePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsConsumed())
	{
		UpdateCompletionVisual();
		return;
	}

	if (IsValid(LightningTarget) && !LightningTarget->IsDead())
	{
		UpdateLightning(LightningOrigin->GetComponentLocation(), LightningTarget->GetActorLocation() + FVector(0.0, 0.0, 35.0));
	}
	else if (CaptureLaser->IsVisible() || CaptureLaser->IsActive())
	{
		CaptureLaser->DeactivateImmediate();
		CaptureLaser->SetVisibility(false);
	}

	// 점령 중(번개가 플레이어에게 이어진 동안)에만 충전 루프
	if (GetNetMode() != NM_DedicatedServer)
	{
		SetChannelSoundActive(CaptureLaser->IsActive());
	}
}

void ATBCapturePoint::SetChannelSoundActive(bool bActive)
{
	if (bActive == IsValid(ChannelSound))
	{
		return;
	}

	if (bActive)
	{
		ChannelSound = UGameplayStatics::SpawnSoundAttached(ChannelLoopSound, LightningOrigin);
		return;
	}

	ChannelSound->FadeOut(0.3f, 0.0f);
	ChannelSound = nullptr;
}

void ATBCapturePoint::UpdateLightning(const FVector& Start, const FVector& End)
{
	if (!CaptureLaser->GetAsset() || FVector::DistSquared(Start, End) < 1.0)
	{
		CaptureLaser->DeactivateImmediate();
		CaptureLaser->SetVisibility(false);
		return;
	}

	CaptureLaser->SetVariableVec3(BeamEndParameter, End);
	CaptureLaser->SetVisibility(true);
	if (!CaptureLaser->IsActive()) CaptureLaser->Activate(true);
}
