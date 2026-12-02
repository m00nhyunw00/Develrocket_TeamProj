#include "PCG/CityLayoutCoordinator.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/TBCapturePoint.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogCityCapturePoints, Log, All);

namespace
{
    constexpr int32 CaptureCandidatesPerFrame = 8;
    constexpr double CaptureMinimumSpacing = 2600.0;
}

void ACityLayoutCoordinator::UpdateBattlefieldCapturePoints()
{
    if (!bLocalCityReady) return;

    if (!BattlefieldLevel.IsValid())
    {
        TActorIterator<ATBLevelManager> Level(GetWorld());
        if (!Level) return;
        BattlefieldLevel = *Level;
    }
    const ATBLevelManager& Level = *BattlefieldLevel.Get();
    if (!Level.IsMatchStarted()) return;
    if (Level.IsMatchEnded())
    {
        ClearBattlefieldCapturePoints();
        return;
    }

    bool bNight = false;
    if (!TryGetBattlefieldNight(bNight)) return;

    BattlefieldCapturePoints.RemoveAllSwap([](const TWeakObjectPtr<ATBCapturePoint>& Point)
    {
        return !Point.IsValid() || Point->IsConsumed();
    });
    for (const TWeakObjectPtr<ATBCapturePoint>& Point : BattlefieldCapturePoints)
    {
        Point->SetCityNight(bNight);
    }

    if (bNight)
    {
        CancelBattlefieldCaptureSpawn();
        bPlacedCapturePointsThisDay = false;
    }
    else if (!bPlacedCapturePointsThisDay)
    {
        SpawnBattlefieldCapturePoints(Level);
    }
}

bool ACityLayoutCoordinator::TryGetBattlefieldNight(bool& bOutIsNight)
{
    double Hour;
    if (!TryGetBattlefieldHour(Hour)) return false;
    bOutIsNight = Hour >= DuskHour || Hour <= DawnHour;
    return true;
}

bool ACityLayoutCoordinator::TryGetBattlefieldHour(double& OutHour)
{
    if (!BattlefieldSky.IsValid())
    {
        static const FSoftClassPath SkyClassPath(
            TEXT("/Game/_Assets/_Original/DayNightCycle/Components/BP_DayNightCycle.BP_DayNightCycle_C"));
        UClass* SkyClass = SkyClassPath.ResolveClass();
        if (!SkyClass) return false;
        TActorIterator<AActor> Sky(GetWorld(), SkyClass);
        if (!Sky) return false;
        BattlefieldSky = *Sky;
    }

    const AActor* Sky = BattlefieldSky.Get();
    const FNumericProperty* Time = FindFProperty<FNumericProperty>(Sky->GetClass(), TEXT("Time"));
    if (!Time || !Time->IsFloatingPoint()) return false;
    const double Hour = Time->GetFloatingPointPropertyValue(Time->ContainerPtrToValuePtr<void>(Sky));
    if (!FMath::IsFinite(Hour)) return false;
    OutHour = Hour;
    return true;
}

void ACityLayoutCoordinator::SpawnBattlefieldCapturePoints(const ATBLevelManager& Level)
{
    UWorld* World = GetWorld();
    int32 PlayerCount = 0;
    for (auto It = World->GetPlayerControllerIterator(); It; ++It)
    {
        const APlayerController* Controller = It->Get();
        const ATBPlayerState* State = Controller ? Controller->GetPlayerState<ATBPlayerState>() : nullptr;
        if (IsValid(State) && !State->IsInactive() && !State->IsOnlyASpectator()) ++PlayerCount;
    }
    if (PlayerCount == 0) return;

    AActor* Floor = nullptr;
    FBox SpawnBounds(ForceInit);
    int32 SpawnAttempts = 0;
    float TraceHeight = 0.0f;
    if (!Level.GetSpawnFloorSearchParameters(Floor, SpawnBounds, SpawnAttempts, TraceHeight)) return;
    bPlacedCapturePointsThisDay = true;
    ++CaptureDayIndex;

    PendingCaptureSites = GetCaptureRoadSites(static_cast<int32>(HashCombine(
        GetTypeHash(Layout.Seed), GetTypeHash(CaptureDayIndex))));
    CaptureSpawnFloor = Floor;
    CaptureSpawnBounds = SpawnBounds;
    TargetCapturePointCount = PlayerCount;
    NextCaptureSite = 0;
    BattlefieldCaptureSpawnTimer = GetWorldTimerManager().SetTimerForNextTick(
        this, &ThisClass::ProcessBattlefieldCaptureSpawn);
}

void ACityLayoutCoordinator::ProcessBattlefieldCaptureSpawn()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CapturePoint_SpawnBatch);
    const ATBLevelManager* Level = BattlefieldLevel.Get();
    AActor* Floor = CaptureSpawnFloor.Get();
    bool bNight = false;
    if (!bLocalCityReady || !Level || Level->IsMatchEnded() || !Floor || !TryGetBattlefieldNight(bNight) || bNight)
    {
        CancelBattlefieldCaptureSpawn();
        return;
    }

    BattlefieldCapturePoints.RemoveAllSwap([](const TWeakObjectPtr<ATBCapturePoint>& Point)
    {
        return !Point.IsValid() || Point->IsConsumed();
    });

    UWorld* World = GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BattlefieldCaptureRoad), true, this);
    Query.bIgnoreTouches = true;
    for (int32 Checked = 0; Checked < CaptureCandidatesPerFrame && NextCaptureSite < PendingCaptureSites.Num()
        && BattlefieldCapturePoints.Num() < TargetCapturePointCount; ++Checked)
    {
        const FVector Site = PendingCaptureSites[NextCaptureSite++];
        if (!CaptureSpawnBounds.IsInsideXY(Site)) continue;
        if (BattlefieldCapturePoints.ContainsByPredicate([&Site](const TWeakObjectPtr<ATBCapturePoint>& Point)
        {
            return FVector::DistSquared2D(Point->GetActorLocation(), Site) < FMath::Square(CaptureMinimumSpacing);
        })) continue;

        FHitResult Ground;
        {
            TRACE_CPUPROFILER_EVENT_SCOPE(CapturePoint_ValidateSite);
            if (!World->LineTraceSingleByChannel(Ground, Site + FVector(0, 0, 260), Site - FVector(0, 0, 220), ECC_Pawn, Query)
                || Ground.GetActor() != Floor || Ground.ImpactNormal.Z < 0.7) continue;
            if (World->OverlapBlockingTestByChannel(Ground.ImpactPoint + FVector(0, 0, 155), FQuat::Identity,
                ECC_Pawn, FCollisionShape::MakeCapsule(115.0f, 145.0f), Query)) continue;
        }

        TRACE_CPUPROFILER_EVENT_SCOPE(CapturePoint_SpawnActor);
        const FTransform Transform(FRotator::ZeroRotator, Ground.ImpactPoint);
        if (ATBCapturePoint* Point = World->SpawnActorDeferred<ATBCapturePoint>(BattlefieldCapturePointClass,
            Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
        {
            Point->EnableCityBeacon();
            Point->FinishSpawning(Transform);
            if (IsValid(Point)) BattlefieldCapturePoints.Add(Point);
        }
        break;
    }

    if (BattlefieldCapturePoints.Num() < TargetCapturePointCount && NextCaptureSite < PendingCaptureSites.Num())
    {
        BattlefieldCaptureSpawnTimer = GetWorldTimerManager().SetTimerForNextTick(
            this, &ThisClass::ProcessBattlefieldCaptureSpawn);
        return;
    }
    UE_LOG(LogCityCapturePoints, Log, TEXT("Day %d: %d/%d capture points, checked %d/%d road candidates."),
        CaptureDayIndex, BattlefieldCapturePoints.Num(), TargetCapturePointCount, NextCaptureSite, PendingCaptureSites.Num());
    CancelBattlefieldCaptureSpawn();
}

void ACityLayoutCoordinator::CancelBattlefieldCaptureSpawn()
{
    GetWorldTimerManager().ClearTimer(BattlefieldCaptureSpawnTimer);
    PendingCaptureSites.Reset();
    CaptureSpawnFloor.Reset();
    NextCaptureSite = 0;
    TargetCapturePointCount = 0;
}

void ACityLayoutCoordinator::ClearBattlefieldCapturePoints()
{
    CancelBattlefieldCaptureSpawn();
    for (const TWeakObjectPtr<ATBCapturePoint>& Point : BattlefieldCapturePoints)
    {
        if (Point.IsValid() && !Point->IsConsumed()) Point->Destroy();
    }
    BattlefieldCapturePoints.Reset();
    BattlefieldSky.Reset();
    bPlacedCapturePointsThisDay = false;
    CaptureDayIndex = 0;
}
