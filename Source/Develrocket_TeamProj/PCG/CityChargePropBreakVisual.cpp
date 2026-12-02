#include "PCG/CityChargePropBreakVisual.h"
#include "Audio/TBAudioTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float SettledDebrisLifetime = 10.f;
constexpr double CaptureGroundSearchDepth = 1500.0;

TOptional<double> FindCaptureGround(UWorld& World, const FVector& LandingPoint, const FCollisionQueryParams& Query)
{
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<FHitResult> Hits;
    World.LineTraceMultiByObjectType(Hits, LandingPoint + FVector(0, 0, 45),
        LandingPoint - FVector(0, 0, CaptureGroundSearchDepth), Objects, Query);
    for (const FHitResult& Hit : Hits)
    {
        const UPrimitiveComponent* Ground = Hit.GetComponent();
        if (Ground && Ground->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && Hit.ImpactNormal.Z > 0.65)
        {
            return Hit.ImpactPoint.Z;
        }
    }
    return {};
}

// 파괴음 후보 (Kenney impact 팩 이름 규칙: <이름>_000 ~)
TArray<TObjectPtr<USoundBase>> LoadImpactSounds(const TCHAR* SoundName, int32 Count)
{
    TArray<TObjectPtr<USoundBase>> Sounds;
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FString Name = FString::Printf(TEXT("%s_%03d"), SoundName, Index);
        const FString Path = FString::Printf(TEXT("/Game/_Game/Audio/SFX/Impact/%s.%s"), *Name, *Name);
        const ConstructorHelpers::FObjectFinder<USoundBase> Asset(*Path);
        if (Asset.Succeeded()) Sounds.Add(Asset.Object);
    }
    return Sounds;
}

TArray<TObjectPtr<UStaticMesh>> LoadFragmentMeshes(const TCHAR* PropName, int32 Count)
{
    TArray<TObjectPtr<UStaticMesh>> Meshes;
    Meshes.Reserve(Count);
    for (int32 Index = 1; Index <= Count; ++Index)
    {
        const FString Name = FString::Printf(TEXT("SM_Charge_%s_%02d"), PropName, Index);
        const FString Path = FString::Printf(TEXT("/Game/_Assets/Particles/City/Fragments/%s.%s"), *Name, *Name);
        const ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(*Path);
        if (Asset.Succeeded()) Meshes.Add(Asset.Object);
    }
    return Meshes;
}
}

ACityChargePropBreakVisual::ACityChargePropBreakVisual()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FragmentOrigin")));
    static const auto BollardAssets = LoadFragmentMeshes(TEXT("Bollard"), 5);
    static const auto StreetlightAssets = LoadFragmentMeshes(TEXT("Streetlight"), 6);
    BollardFragments = BollardAssets;
    StreetlightFragments = StreetlightAssets;

    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DustAsset(
        TEXT("/Game/_Assets/Particles/City/NS_ChargePropDust.NS_ChargePropDust"));
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SparkAsset(
        TEXT("/Game/_Assets/Particles/City/NS_ChargeStreetlightSparks.NS_ChargeStreetlightSparks"));
    Dust = DustAsset.Object;
    Sparks = SparkAsset.Object;

    static const auto StreetlightSoundAssets = []
    {
        TArray<TObjectPtr<USoundBase>> Sounds = LoadImpactSounds(TEXT("impactMetal_heavy"), 5);
        Sounds.Append(LoadImpactSounds(TEXT("impactGlass_heavy"), 5));
        return Sounds;
    }();
    static const auto BollardSoundAssets = LoadImpactSounds(TEXT("impactPlate_heavy"), 5);
    static const auto CapturePointSoundAssets = LoadImpactSounds(TEXT("impactMining"), 5);
    StreetlightBreakSounds = StreetlightSoundAssets;
    BollardBreakSounds = BollardSoundAssets;
    CapturePointBreakSounds = CapturePointSoundAssets;
}

void ACityChargePropBreakVisual::Play(UStaticMesh& Mesh, const FVector& Direction, bool bStreetlight)
{
    PlayFragments(Mesh, bStreetlight ? StreetlightFragments : BollardFragments, Direction, bStreetlight, false);
}

void ACityChargePropBreakVisual::PlayCapturePoint(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes,
    const UStaticMesh* StationaryMesh)
{
    PlayFragments(Mesh, Meshes, FVector::ForwardVector, true, true, StationaryMesh);
}

void ACityChargePropBreakVisual::PlayFragments(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes,
    const FVector& Direction, bool bStreetlight, bool bCapturePoint, const UStaticMesh* StationaryMesh)
{
    InitialTransform = GetActorTransform();
    const FVector TravelDirection = Direction.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);

    const FBox Bounds = Mesh.GetBoundingBox();
    const FVector Center = Bounds.GetCenter();
    const FVector Base(Center.X, Center.Y, Bounds.Min.Z);
    const FVector WorldBase = InitialTransform.TransformPosition(Base);

    // 점령 지점 붕괴·가로등·볼라드 파괴음 (이 연출은 각 화면에서 따로 생성됨)
    UGameplayStatics::PlaySoundAtLocation(this, TBAudio::PickRandom(bCapturePoint ? CapturePointBreakSounds
        : bStreetlight ? StreetlightBreakSounds : BollardBreakSounds), WorldBase);

    if (Dust)
    {
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Dust, WorldBase, FRotator::ZeroRotator);
    }
    if (bStreetlight && Sparks)
    {
        const FVector LampHead = InitialTransform.TransformPosition(FVector(Center.X, Center.Y, Bounds.Max.Z));
        const FVector SparkDirection = (TravelDirection + FVector(0.0, 0.0, -0.35)).GetSafeNormal();
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Sparks, LampHead, SparkDirection.Rotation());
    }

    Fragments.Reserve(Meshes.Num());
    FRandomStream Random(GetTypeHash(FIntPoint(FMath::RoundToInt(WorldBase.X), FMath::RoundToInt(WorldBase.Y))));
    const double BaseHeight = InitialTransform.GetLocation().Z;
    const FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(CityChargeDebrisGround), true, this);
    const FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
    bool bHasStationaryFragment = false;
    for (UStaticMesh* FragmentMesh : Meshes)
    {
        if (!IsValid(FragmentMesh)) continue;
        UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
        Component->SetupAttachment(GetRootComponent());
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(false);
        Component->SetStaticMesh(FragmentMesh);
        AddInstanceComponent(Component);
        Component->RegisterComponent();
        if (FragmentMesh == StationaryMesh)
        {
            bHasStationaryFragment = true;
            continue;
        }

        const FVector LaunchDirection = TravelDirection.RotateAngleAxis(
            bCapturePoint ? Random.FRandRange(-180.f, 180.f) : Random.FRandRange(-65.f, 65.f), FVector::UpVector);
        FFragmentMotion& Fragment = Fragments.AddDefaulted_GetRef();
        Fragment.Component = Component;
        Fragment.Bounds = FragmentMesh->GetBoundingBox();
        Fragment.StartPivot = InitialTransform.TransformPosition(Fragment.Bounds.GetCenter());
        Fragment.Displacement = LaunchDirection * Random.FRandRange(bStreetlight ? 125.f : 70.f, bStreetlight ? 370.f : 210.f);
        Fragment.SpinAxis = FVector::CrossProduct(FVector::UpVector, LaunchDirection);
        const int32 SpinQuarterTurns = 1 + 2 * Random.RandRange(0, 2);
        const double SpinSign = Random.RandRange(0, 1) ? 1.0 : -1.0;
        Fragment.SpinRadians = FMath::DegreesToRadians(90.0 * SpinQuarterTurns * SpinSign);
        Fragment.Lift = Random.FRandRange(20.f, bStreetlight ? 105.f : 80.f);
        const FVector Extent = Fragment.Bounds.GetExtent();
        if (bCapturePoint)
        {
            // Settle on a local bounding-box face so an empty rotated corner cannot hold the mesh above the floor.
            const FVector LocalAxis = InitialTransform.InverseTransformVectorNoScale(Fragment.SpinAxis);
            const FVector FaceAxis = FMath::Abs(LocalAxis.X) >= FMath::Abs(LocalAxis.Y)
                ? FVector(FMath::Sign(LocalAxis.X), 0.0, 0.0)
                : FVector(0.0, FMath::Sign(LocalAxis.Y), 0.0);
            Fragment.SpinAxis = InitialTransform.TransformVectorNoScale(FaceAxis);
            if (FMath::Max(Extent.X, Extent.Y) > 70.0)
            {
                Fragment.Displacement *= 0.24;
                Fragment.Lift *= 0.35;
                Fragment.SpinRadians = SpinQuarterTurns > 1 ? FMath::DegreesToRadians(90.0 * SpinSign) : 0.0;
            }
        }
        Fragment.Duration = Random.FRandRange(0.55f, bStreetlight ? 1.15f : 0.95f);
        MotionDuration = FMath::Max(MotionDuration, Fragment.Duration);

        FVector LandingPoint = Fragment.StartPivot + Fragment.Displacement;
        if (bCapturePoint)
        {
            LandingPoint.Z = WorldBase.Z;
            const TOptional<double> GroundHeight = FindCaptureGround(*GetWorld(), LandingPoint, GroundQuery);
            Fragment.bFallsWithoutGround = !GroundHeight.IsSet();
            Fragment.GroundHeight = GroundHeight.Get(WorldBase.Z);
            continue;
        }

        LandingPoint.Z = BaseHeight;
        FHitResult GroundHit;
        const bool bHasGround = GetWorld()->LineTraceSingleByObjectType(GroundHit, LandingPoint + FVector(0, 0, 45),
            LandingPoint - FVector(0, 0, 75), GroundObjects, GroundQuery) && GroundHit.ImpactNormal.Z > 0.65;
        Fragment.GroundHeight = bHasGround ? GroundHit.ImpactPoint.Z : BaseHeight;
    }

    if (Fragments.IsEmpty())
    {
        if (bHasStationaryFragment) SetLifeSpan(SettledDebrisLifetime);
        else Destroy();
        return;
    }
    SetActorTickEnabled(true);
}

void ACityChargePropBreakVisual::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float PreviousAge = Age;
    Age += DeltaSeconds;

    for (const FFragmentMotion& Fragment : Fragments)
    {
        if (PreviousAge >= Fragment.Duration && !Fragment.bFallsWithoutGround) continue;

        const double Progress = FMath::Min(Age / Fragment.Duration, 1.f);
        const FQuat Rotation = FQuat(Fragment.SpinAxis, Fragment.SpinRadians * Progress) * InitialTransform.GetRotation();
        FTransform Pose(Rotation, FVector::ZeroVector, InitialTransform.GetScale3D());
        const FVector Center = Pose.TransformVector(Fragment.Bounds.GetCenter());
        const FBox RotatedBounds = Fragment.Bounds.TransformBy(Pose);
        const double LandingHeight = Fragment.GroundHeight + Center.Z - RotatedBounds.Min.Z;

        FVector Pivot = Fragment.StartPivot + Fragment.Displacement * (Progress * (2.0 - Progress));
        const double Lift = Fragment.Lift * 4.0 * Progress * (1.0 - Progress);
        if (Fragment.bFallsWithoutGround)
        {
            Pivot.Z = Fragment.StartPivot.Z + Lift + 0.5 * GetWorld()->GetGravityZ() * FMath::Square(static_cast<double>(Age));
        }
        else
        {
            Pivot.Z = FMath::Max(FMath::Lerp(Fragment.StartPivot.Z, LandingHeight, Progress * Progress) + Lift, LandingHeight);
        }
        Pose.SetLocation(Pivot - Center);
        Fragment.Component->SetWorldTransform(Pose);
    }

    if (PreviousAge < MotionDuration && Age >= MotionDuration)
    {
        if (!Fragments.ContainsByPredicate([](const FFragmentMotion& Fragment) { return Fragment.bFallsWithoutGround; }))
        {
            SetActorTickEnabled(false);
        }
        SetLifeSpan(SettledDebrisLifetime);
    }
}
