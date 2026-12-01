#include "PCG/CityChargePropBreakVisual.h"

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
}

void ACityChargePropBreakVisual::Play(UStaticMesh& Mesh, const FVector& Direction, bool bStreetlight)
{
    PlayFragments(Mesh, bStreetlight ? StreetlightFragments : BollardFragments, Direction, bStreetlight, false);
}

void ACityChargePropBreakVisual::PlayCapturePoint(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes)
{
    PlayFragments(Mesh, Meshes, FVector::ForwardVector, true, true);
}

void ACityChargePropBreakVisual::PlayFragments(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes,
    const FVector& Direction, bool bStreetlight, bool bRadialScatter)
{
    InitialTransform = GetActorTransform();
    const FVector TravelDirection = Direction.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);

    const FBox Bounds = Mesh.GetBoundingBox();
    const FVector Center = Bounds.GetCenter();
    const FVector Base(Center.X, Center.Y, Bounds.Min.Z);
    const FVector WorldBase = InitialTransform.TransformPosition(Base);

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

        const FVector LaunchDirection = TravelDirection.RotateAngleAxis(
            bRadialScatter ? Random.FRandRange(-180.f, 180.f) : Random.FRandRange(-65.f, 65.f), FVector::UpVector);
        FFragmentMotion& Fragment = Fragments.AddDefaulted_GetRef();
        Fragment.Component = Component;
        Fragment.Bounds = FragmentMesh->GetBoundingBox();
        Fragment.StartPivot = InitialTransform.TransformPosition(Fragment.Bounds.GetCenter());
        Fragment.Displacement = LaunchDirection * Random.FRandRange(bStreetlight ? 125.f : 70.f, bStreetlight ? 370.f : 210.f);
        Fragment.SpinAxis = FVector::CrossProduct(FVector::UpVector, LaunchDirection);
        const double SpinDegrees = 90.0 + 180.0 * Random.RandRange(0, 2);
        Fragment.SpinRadians = FMath::DegreesToRadians(SpinDegrees * (Random.RandRange(0, 1) ? 1.0 : -1.0));
        Fragment.Lift = Random.FRandRange(20.f, bStreetlight ? 105.f : 80.f);
        const FVector Extent = Fragment.Bounds.GetExtent();
        if (bRadialScatter && FMath::Max(Extent.X, Extent.Y) > 70.0)
        {
            Fragment.Displacement *= 0.24;
            Fragment.Lift *= 0.35;
            Fragment.SpinRadians *= 0.24;
        }
        Fragment.Duration = Random.FRandRange(0.55f, bStreetlight ? 1.15f : 0.95f);
        MotionDuration = FMath::Max(MotionDuration, Fragment.Duration);

        FVector LandingPoint = Fragment.StartPivot + Fragment.Displacement;
        LandingPoint.Z = BaseHeight;
        FHitResult GroundHit;
        const bool bHasGround = GetWorld()->LineTraceSingleByObjectType(GroundHit, LandingPoint + FVector(0, 0, 45),
            LandingPoint - FVector(0, 0, 75), GroundObjects, GroundQuery) && GroundHit.ImpactNormal.Z > 0.65;
        Fragment.GroundHeight = bHasGround ? GroundHit.ImpactPoint.Z : BaseHeight;
    }

    if (Fragments.IsEmpty())
    {
        Destroy();
        return;
    }
    SetActorTickEnabled(true);
}

void ACityChargePropBreakVisual::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float PreviousAge = Age;
    Age = FMath::Min(PreviousAge + DeltaSeconds, MotionDuration);

    for (const FFragmentMotion& Fragment : Fragments)
    {
        if (PreviousAge >= Fragment.Duration) continue;

        const double Progress = FMath::Min(Age / Fragment.Duration, 1.f);
        const FQuat Rotation = FQuat(Fragment.SpinAxis, Fragment.SpinRadians * Progress) * InitialTransform.GetRotation();
        FTransform Pose(Rotation, FVector::ZeroVector, InitialTransform.GetScale3D());
        const FVector Center = Pose.TransformVector(Fragment.Bounds.GetCenter());
        const FBox RotatedBounds = Fragment.Bounds.TransformBy(Pose);
        const double LandingHeight = Fragment.GroundHeight + Center.Z - RotatedBounds.Min.Z;

        FVector Pivot = Fragment.StartPivot + Fragment.Displacement * (Progress * (2.0 - Progress));
        Pivot.Z = FMath::Lerp(Fragment.StartPivot.Z, LandingHeight, Progress * Progress)
            + Fragment.Lift * 4.0 * Progress * (1.0 - Progress);
        Pivot.Z = FMath::Max(Pivot.Z, LandingHeight);
        Pose.SetLocation(Pivot - Center);
        Fragment.Component->SetWorldTransform(Pose);
    }

    if (Age >= MotionDuration)
    {
        SetActorTickEnabled(false);
        SetLifeSpan(SettledDebrisLifetime);
    }
}
