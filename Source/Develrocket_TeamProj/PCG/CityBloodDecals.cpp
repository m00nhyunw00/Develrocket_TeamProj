#include "PCG/CityLayoutCoordinator.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "Framework/TBLevelManager.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"

DEFINE_LOG_CATEGORY_STATIC(LogCityBlood, Log, All);

namespace
{
    const FName BuildingTag(TEXT("PCG_BlockPackedBuilding"));

    TArray<UMaterialInterface*> LoadBloodMaterials(const TArray<TSoftObjectPtr<UMaterialInterface>>& Sources)
    {
        TArray<UMaterialInterface*> Materials;
        for (const TSoftObjectPtr<UMaterialInterface>& Source : Sources)
        {
            if (UMaterialInterface* Material = Source.Get()) Materials.Add(Material);
        }
        return Materials;
    }

}

void ACityLayoutCoordinator::PreloadCityBloodMaterials()
{
    if (GetNetMode() == NM_DedicatedServer || MaxFloorBloodDecals <= 0) return;
    TArray<FSoftObjectPath> Paths;
    for (const auto& Source : FloorBloodSources) if (!Source.IsNull()) Paths.AddUnique(Source.ToSoftObjectPath());
    if (Paths.IsEmpty()) return;
    CityBloodMaterialLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
        FStreamableDelegate::CreateWeakLambda(this, [this]
        {
            if (bInitialized && bLocalCityReady && CompletedRevision == Layout.Revision
                && CityBloodDecals.IsEmpty()) BuildCityBlood();
        }));
}

void ACityLayoutCoordinator::BuildCityBlood()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(City_BuildBlood);
    ClearCityBlood();
    UWorld* World = GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer || !CityPCG) return;

    const int32 FloorLimit = FMath::Clamp(MaxFloorBloodDecals, 0, 1000);
    if (FloorLimit == 0) return;

    const TArray<UMaterialInterface*> FloorMaterials = LoadBloodMaterials(FloorBloodSources);
    if (FloorMaterials.IsEmpty())
    {
        UE_LOG(LogCityBlood, Warning, TEXT("Could not prepare floor blood decal materials."));
    }

    TActorIterator<ATBLevelManager> Manager(World);
    AActor* Floor = nullptr;
    FBox FloorBounds(ForceInit);
    int32 Attempts = 0;
    float TraceHeight = 0.0f;
    const bool bHasFloor = Manager && Manager->GetSpawnFloorSearchParameters(Floor, FloorBounds, Attempts, TraceHeight);

    FCollisionQueryParams Query(SCENE_QUERY_STAT(CityBloodSurface), true, this);
    for (TActorIterator<APawn> Pawn(World); Pawn; ++Pawn) Query.AddIgnoredActor(*Pawn);
    FRandomStream Random(HashCombine(GetTypeHash(Layout.Seed), 0x42B100D5u));
    int32 FloorCount = 0;

    const auto AddDecal = [&](const FHitResult& Hit, const TArray<UMaterialInterface*>& Materials)
    {
        if (Materials.IsEmpty()) return;
        UDecalComponent* Decal = NewObject<UDecalComponent>(this, NAME_None, RF_Transient);
        AddInstanceComponent(Decal);
        Decal->SetMobility(EComponentMobility::Movable);
        Decal->SetDecalMaterial(Materials[Random.RandRange(0, Materials.Num() - 1)]);
        Decal->ComponentTags.Add(TEXT("CityBloodFloor"));
        const double Size = Random.FRandRange(140.0f, 370.0f);
        Decal->DecalSize = FVector(20.0, Size, Size * Random.FRandRange(0.8f, 1.25f));
        const FVector Projection = -Hit.ImpactNormal.GetSafeNormal();
        const FQuat SurfaceRotation = FQuat::FindBetweenNormals(FVector::ForwardVector, Projection);
        const float Angle = FMath::DegreesToRadians(Random.FRandRange(-180.0f, 180.0f));
        Decal->SetWorldLocationAndRotation(Hit.ImpactPoint, FQuat(Projection, Angle) * SurfaceRotation);
        Decal->SetFadeScreenSize(0.005f);
        CityBloodDecals.Add(Decal);
    };

    const auto PlaceFloor = [&](const FVector2D& XY)
    {
        if (!bHasFloor || FloorCount >= FloorLimit || !FloorBounds.IsInsideXY(FVector(XY, FloorBounds.Max.Z))) return;
        FHitResult Hit;
        const FVector Start(XY, FloorBounds.Max.Z + 700.0);
        const FVector End(XY, FloorBounds.Max.Z - 400.0);
        if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query)
            && Hit.ImpactNormal.Z > 0.8 && FMath::Abs(Hit.ImpactPoint.Z - FloorBounds.Max.Z) < 250.0)
        {
            AddDecal(Hit, FloorMaterials);
            if (!FloorMaterials.IsEmpty()) ++FloorCount;
        }
    };

    const TArray<FVector> Roads = GetCaptureRoadSites(Layout.Seed);
    for (const FVector& Road : Roads)
    {
        for (int32 Index = 0; Index < 5 && FloorCount < FloorLimit; ++Index)
        {
            PlaceFloor(FVector2D(Road.X + Random.FRandRange(-900.0f, 900.0f), Road.Y + Random.FRandRange(-900.0f, 900.0f)));
        }
    }

    TArray<AActor*> Buildings;
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        if (It->ActorHasTag(BuildingTag)) Buildings.Add(*It);
    }
    Buildings.Sort([](const AActor& A, const AActor& B)
    {
        const FVector P = A.GetActorLocation();
        const FVector Q = B.GetActorLocation();
        if (P.X != Q.X) return P.X < Q.X;
        if (P.Y != Q.Y) return P.Y < Q.Y;
        return P.Z < Q.Z;
    });
    for (int32 Index = Buildings.Num() - 1; Index > 0; --Index)
    {
        Buildings.Swap(Index, Random.RandRange(0, Index));
    }

    for (const AActor* Building : Buildings)
    {
        FVector Center, Extent;
        Building->GetActorBounds(false, Center, Extent, true);
        if (Extent.X < 100.0 || Extent.Y < 100.0) continue;
        for (int32 Side = 0; Side < 4; ++Side)
        {
            const bool bAlongX = Side < 2;
            const double Sign = Side % 2 == 0 ? 1.0 : -1.0;
            const FVector Outward = bAlongX ? FVector(Sign, 0, 0) : FVector(0, Sign, 0);
            const FVector Tangent = bAlongX ? FVector(0, 1, 0) : FVector(1, 0, 0);
            const double Depth = bAlongX ? Extent.X : Extent.Y;
            const double Width = bAlongX ? Extent.Y : Extent.X;
            FVector WallCenter = Center + Tangent * Random.FRandRange(-0.65f, 0.65f) * Width;
            WallCenter.Z = bHasFloor ? FloorBounds.Max.Z + Random.FRandRange(80.0f, 210.0f) : Center.Z - Extent.Z + 150.0;
            const FVector GroundPoint = WallCenter + Outward * (Depth + Random.FRandRange(100.0f, 550.0f));
            PlaceFloor(FVector2D(GroundPoint));
        }
    }

    UE_LOG(LogCityBlood, Display, TEXT("Revision %d: %d floor blood decals from %d buildings and %d road sites."),
        Layout.Revision, FloorCount, Buildings.Num(), Roads.Num());
    if (!CityBloodDecals.IsEmpty())
    {
        CityBloodRegistrationTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RegisterCityBloodDecals);
    }
}

void ACityLayoutCoordinator::RegisterCityBloodDecals()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(City_RegisterBloodDecals);
    if (!bInitialized || !bLocalCityReady || CompletedRevision != Layout.Revision) return;
    constexpr int32 DecalsPerFrame = 24;
    const int32 End = FMath::Min(NextCityBloodDecal + DecalsPerFrame, CityBloodDecals.Num());
    for (; NextCityBloodDecal < End; ++NextCityBloodDecal)
    {
        if (UDecalComponent* Decal = CityBloodDecals[NextCityBloodDecal]) Decal->RegisterComponent();
    }
    if (NextCityBloodDecal < CityBloodDecals.Num())
    {
        CityBloodRegistrationTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RegisterCityBloodDecals);
    }
}

void ACityLayoutCoordinator::ClearCityBlood()
{
    GetWorldTimerManager().ClearTimer(CityBloodRegistrationTimer);
    NextCityBloodDecal = 0;
    for (UDecalComponent* Decal : CityBloodDecals)
    {
        if (IsValid(Decal)) Decal->DestroyComponent();
    }
    CityBloodDecals.Reset();
}
