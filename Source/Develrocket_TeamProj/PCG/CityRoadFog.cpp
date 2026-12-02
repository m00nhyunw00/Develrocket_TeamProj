#include "PCG/CityLayoutCoordinator.h"

#include "Components/LocalFogVolumeComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/TBLevelManager.h"
#include "PCGComponent.h"
#include "PCGManagedResource.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogCityRoadFog, Log, All);

namespace
{
    struct FSidewalkBlock
    {
        FBox2D Bounds;
        double Elevation;
    };

    bool ReadSidewalkSpan(const AActor& Sidewalk, FName Name, double& Span)
    {
        const FNumericProperty* Property = FindFProperty<FNumericProperty>(Sidewalk.GetClass(), Name);
        if (!Property || !Property->IsFloatingPoint()) return false;
        Span = Property->GetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(&Sidewalk));
        return FMath::IsFinite(Span) && Span > 0.0;
    }

    TArray<FSidewalkBlock> CollectSidewalkBlocks(const UPCGComponent& City)
    {
        static const FName SidewalkTag(TEXT("PCG_CitySidewalk"));
        static const FName SidewalkClassName(TEXT("BP_CitySidewalk_Assembly_C"));
        TArray<FSidewalkBlock> Blocks;
        City.ForEachConstManagedResource([&Blocks](const UPCGManagedResource* Resource)
        {
            const UPCGManagedActors* Actors = Cast<UPCGManagedActors>(Resource);
            if (!Actors) return;

            for (const TSoftObjectPtr<AActor>& ActorRef : Actors->GetConstGeneratedActors())
            {
                const AActor* Sidewalk = ActorRef.Get();
                if (!IsValid(Sidewalk) || Sidewalk->IsActorBeingDestroyed()) continue;
                if (!Sidewalk->ActorHasTag(SidewalkTag) && Sidewalk->GetClass()->GetFName() != SidewalkClassName) continue;

                double SpanX, SpanY;
                if (!ReadSidewalkSpan(*Sidewalk, TEXT("CornerSpanX"), SpanX) ||
                    !ReadSidewalkSpan(*Sidewalk, TEXT("CornerSpanY"), SpanY)) continue;

                const FTransform& Frame = Sidewalk->GetActorTransform();
                FBox2D Bounds(ForceInit);
                for (double X : {-0.5 * SpanX, 0.5 * SpanX})
                {
                    for (double Y : {-0.5 * SpanY, 0.5 * SpanY})
                        Bounds += FVector2D(Frame.TransformPositionNoScale(FVector(X, Y, 0.0)));
                }
                Blocks.Add({Bounds, Frame.GetLocation().Z});
            }
        });
        return Blocks;
    }

}

void ACityLayoutCoordinator::CacheRoadSites()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(City_CacheRoadSites);
    CachedRoadSites.Reset();
    const TArray<FSidewalkBlock> Blocks = CollectSidewalkBlocks(*CityPCG);
    CachedSidewalkBlockCount = Blocks.Num();
    constexpr double MinRoadGap = 200.0;
    constexpr double MaxRoadGap = 3500.0;
    constexpr double MinSharedFrontage = 2000.0;
    for (int32 Index = 0; Index < Blocks.Num(); ++Index)
    {
        const FSidewalkBlock& A = Blocks[Index];
        for (int32 OtherIndex = Index + 1; OtherIndex < Blocks.Num(); ++OtherIndex)
        {
            const FSidewalkBlock& B = Blocks[OtherIndex];
            const FVector2D Min = A.Bounds.Min.ComponentMax(B.Bounds.Min);
            const FVector2D Max = A.Bounds.Max.ComponentMin(B.Bounds.Max);
            const FVector2D Gap = Min - Max;
            const bool bRoadGapX = Gap.X >= MinRoadGap && Gap.X <= MaxRoadGap;
            const bool bRoadGapY = Gap.Y >= MinRoadGap && Gap.Y <= MaxRoadGap;
            const bool bIntersection = bRoadGapX && bRoadGapY;
            const bool bStreet = (bRoadGapX && Gap.Y <= -MinSharedFrontage) ||
                                 (bRoadGapY && Gap.X <= -MinSharedFrontage);
            if (!bIntersection && !bStreet) continue;

            // Diagonal blocks locate a crossing. Facing blocks locate the center of a road segment.
            const FVector2D Center = (Min + Max) * 0.5;
            if (Blocks.ContainsByPredicate([&Center](const FSidewalkBlock& Block)
                { return Block.Bounds.IsInside(Center); })) continue;

            const double Elevation = FMath::Min(A.Elevation, B.Elevation);
            const uint32 PositionHash = HashCombine(GetTypeHash(FMath::RoundToInt64(Center.X)),
                GetTypeHash(FMath::RoundToInt64(Center.Y)));
            CachedRoadSites.Add({FVector(Center.X, Center.Y, Elevation), bIntersection, PositionHash});
        }
    }

}

TArray<ACityLayoutCoordinator::FRoadSite> ACityLayoutCoordinator::GetRankedRoadSites(int32 Seed) const
{
    TRACE_CPUPROFILER_EVENT_SCOPE(City_RankRoadSites);
    TArray<FRoadSite> Sites = CachedRoadSites;
    for (FRoadSite& Site : Sites)
    {
        Site.Rank = HashCombine(GetTypeHash(Seed), Site.PositionHash);
    }
    Sites.Sort([](const FRoadSite& A, const FRoadSite& B)
    {
        if (A.bIntersection != B.bIntersection) return A.bIntersection;
        if (A.Rank != B.Rank) return A.Rank < B.Rank;
        if (A.Location.X != B.Location.X) return A.Location.X < B.Location.X;
        if (A.Location.Y != B.Location.Y) return A.Location.Y < B.Location.Y;
        return A.Location.Z < B.Location.Z;
    });
    return Sites;
}

TArray<FVector> ACityLayoutCoordinator::GetCaptureRoadSites(int32 Seed) const
{
    TArray<FVector> Locations;
    const TArray<FRoadSite> Sites = GetRankedRoadSites(Seed);
    Locations.Reserve(Sites.Num());
    for (const FRoadSite& Site : Sites) Locations.Add(Site.Location);
    return Locations;
}

void ACityLayoutCoordinator::BuildRoadFog()
{
    ClearCityFog();
    UWorld* World = GetWorld();
    const int32 VolumeLimit = FMath::Clamp(MaxRoadFogVolumes, 0, 32);
    if (!World || World->GetNetMode() == NM_DedicatedServer || !CityPCG ||
        VolumeLimit == 0 || RoadFogDensity <= 0.0f) return;

    const TArray<FRoadSite> Sites = GetRankedRoadSites(Layout.Seed);
    for (const FRoadSite& Site : Sites)
    {
        if (CityFogVolumes.Num() >= VolumeLimit) break;
        const float Radius = FMath::Max(500.0f, RoadFogRadius) * (Site.bIntersection ? 1.15f : 1.0f);
        const FVector Center = Site.Location + FVector(0.0, 0.0, 100.0);
        const double MinSpacingSquared = FMath::Square(1.6 * Radius);
        if (CityFogVolumes.ContainsByPredicate([&Center, MinSpacingSquared](const ULocalFogVolumeComponent* Fog)
            { return FVector::DistSquared2D(Fog->GetComponentLocation(), Center) < MinSpacingSquared; })) continue;

        ULocalFogVolumeComponent* Fog = NewObject<ULocalFogVolumeComponent>(this, NAME_None, RF_Transient);
        AddInstanceComponent(Fog);
        Fog->SetWorldLocation(Center);
        Fog->SetWorldScale3D(FVector(Radius / ULocalFogVolumeComponent::GetBaseVolumeSize()));
        Fog->SetRadialFogExtinction(RoadFogDensity * 0.8f);
        Fog->SetHeightFogExtinction(RoadFogDensity);
        Fog->SetHeightFogFalloff(1100.0f);
        Fog->SetFogAlbedo(FLinearColor(0.67f, 0.76f, 0.80f));
        // Keep the mist visible in streets where the local fog receives little light.
        Fog->SetFogEmissive(FLinearColor(0.085f, 0.105f, 0.12f));
        Fog->RegisterComponent();
        CityFogVolumes.Add(Fog);
    }
    UE_LOG(LogCityRoadFog, Display, TEXT("Revision %d: placed %d road fog volumes from %d sidewalk blocks (%d candidates)."),
        Layout.Revision, CityFogVolumes.Num(), CachedSidewalkBlockCount, Sites.Num());
}

void ACityLayoutCoordinator::BuildBoundaryFog()
{
    UWorld* World = GetWorld();
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;

    TActorIterator<ATBLevelManager> Manager(World);
    if (!Manager || !Manager->HasSpawnArea()) return;

    AActor* Floor = nullptr;
    FBox SafeBounds(ForceInit);
    int32 MaxAttempts = 0;
    float TraceHeight = 0.0f;
    if (!Manager->GetSpawnFloorSearchParameters(Floor, SafeBounds, MaxAttempts, TraceHeight)) return;

    const FBox FloorBounds = Floor->GetComponentsBoundingBox(false, false);
    const FVector2D OuterMin(FloorBounds.Min);
    const FVector2D OuterMax(FloorBounds.Max);
    const FVector2D InnerMin(SafeBounds.Min);
    const FVector2D InnerMax(SafeBounds.Max);
    // 스폰 경계 밖의 바닥을 겹치지 않는 네 띠로 분할
    const FBox2D Strips[] = {
        FBox2D(OuterMin, FVector2D(OuterMax.X, InnerMin.Y)),
        FBox2D(FVector2D(OuterMin.X, InnerMax.Y), OuterMax),
        FBox2D(FVector2D(OuterMin.X, InnerMin.Y), FVector2D(InnerMin.X, InnerMax.Y)),
        FBox2D(FVector2D(InnerMax.X, InnerMin.Y), FVector2D(OuterMax.X, InnerMax.Y))
    };

    constexpr double TileSize = 3600.0;
    constexpr double FogHeight = 350.0;
    constexpr double InnerRowRadiusScale = 0.8;
    const FLinearColor InnerRowAlbedo = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#124A2A")));
    const FLinearColor InnerRowEmissive = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#A1ED48"))) * 0.13f;
    const int32 InitialFogCount = CityFogVolumes.Num();
    for (const FBox2D& Strip : Strips)
    {
        const FVector2D Size = Strip.GetSize();
        if (Size.X <= 1.0 || Size.Y <= 1.0) continue;
        const int32 CountX = FMath::Clamp(FMath::CeilToInt(Size.X / TileSize), 1, 12);
        const int32 CountY = FMath::Clamp(FMath::CeilToInt(Size.Y / TileSize), 1, 12);
        const FVector2D Step(Size.X / CountX, Size.Y / CountY);
        const double Radius = FMath::Max(700.0, Step.Size() * 0.62);

        for (int32 X = 0; X < CountX; ++X)
        {
            for (int32 Y = 0; Y < CountY; ++Y)
            {
                // 스폰 가능 영역에 면한 첫 줄의 안개만 축소하고 경고색 적용
                const bool bInnerRow =
                    (Strip.Max.Y == InnerMin.Y && Y == CountY - 1) ||
                    (Strip.Min.Y == InnerMax.Y && Y == 0) ||
                    (Strip.Max.X == InnerMin.X && X == CountX - 1) ||
                    (Strip.Min.X == InnerMax.X && X == 0);
                const double FogRadius = bInnerRow ? Radius * InnerRowRadiusScale : Radius;
                const FVector2D Center = Strip.Min + FVector2D((X + 0.5) * Step.X, (Y + 0.5) * Step.Y);
                ULocalFogVolumeComponent* Fog = NewObject<ULocalFogVolumeComponent>(this, NAME_None, RF_Transient);
                AddInstanceComponent(Fog);
                Fog->ComponentTags.Add(TEXT("CityBoundaryFog"));
                Fog->SetWorldLocation(FVector(Center, FloorBounds.Max.Z + FogHeight));
                Fog->SetWorldScale3D(FVector(FogRadius / ULocalFogVolumeComponent::GetBaseVolumeSize()));
                Fog->SetRadialFogExtinction(1.8f);
                Fog->SetHeightFogExtinction(3.2f);
                Fog->SetHeightFogFalloff(1000.0f);
                Fog->SetFogAlbedo(bInnerRow ? InnerRowAlbedo : FLinearColor(0.72f, 1.0f, 0.61f));
                Fog->SetFogEmissive(bInnerRow ? InnerRowEmissive : FLinearColor(0.10f, 0.12f, 0.085f));
                Fog->RegisterComponent();
                CityFogVolumes.Add(Fog);
            }
        }
    }

    UE_LOG(LogCityRoadFog, Display, TEXT("Revision %d: placed %d boundary fog volumes."),
        Layout.Revision, CityFogVolumes.Num() - InitialFogCount);
}

void ACityLayoutCoordinator::ClearCityFog()
{
    for (ULocalFogVolumeComponent* Fog : CityFogVolumes)
    {
        if (IsValid(Fog)) Fog->DestroyComponent();
    }
    CityFogVolumes.Reset();
}
