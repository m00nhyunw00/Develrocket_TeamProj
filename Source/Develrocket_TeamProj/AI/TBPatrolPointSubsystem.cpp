#include "AI/TBPatrolPointSubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "AI/TBPatrolPoint.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "TimerManager.h"
#include "Engine/World.h"

void UTBPatrolPointSubsystem::Deinitialize()
{
	++BuildGeneration;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(BuildTimer);
	Super::Deinitialize();
}

void UTBPatrolPointSubsystem::RequestRebuild()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;
	bPatrolGraphReady = false;
	bBuilding = false;
	++BuildGeneration;
	bPathQueryPending = false;
	ProjectedLocations.Reset();
	BuildIndex = AgentIndex = CandidateIndex = 0;
	BuildCandidates.Reset();
	// Batch point registrations and removals during city generation.
	FTimerManagerTimerParameters TimerParams;
	TimerParams.bLoop = true;
	TimerParams.bMaxOncePerFrame = true;
	TimerParams.FirstDelay = 0.5f;
	World->GetTimerManager().SetTimer(BuildTimer, this, &ThisClass::BuildNextPoint, 0.02f, TimerParams);
}

void UTBPatrolPointSubsystem::BuildNextPoint()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(AI_BuildPatrolLinks);
	UWorld* World = GetWorld();
	UNavigationSystemV1* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Nav) return;
	if (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))
	{
		if (bBuilding) RequestRebuild();
		return;
	}
	if (!bBuilding)
	{
		for (const auto& Point : PatrolPoints) if (Point.IsValid()) Point->ClearPatrolLinks();
		bBuilding = true;
	}
	if (bPathQueryPending) return;
	if (BuildIndex >= PatrolPoints.Num())
	{
		World->GetTimerManager().ClearTimer(BuildTimer);
		bBuilding = false;
		ProjectedLocations.Reset();
		bPatrolGraphReady = true;
		OnPatrolGraphReady.Broadcast();
		return;
	}
	ATBPatrolPoint* StartPoint = PatrolPoints[BuildIndex].Get();
	if (!IsValid(StartPoint))
	{
		++BuildIndex; AgentIndex = CandidateIndex = 0; BuildCandidates.Reset();
		return;
	}
	if (BuildCandidates.IsEmpty() && AgentIndex == 0 && CandidateIndex == 0)
	{
		TArray<ATBPatrolPoint*> Candidates;
		for (const auto& Weak : PatrolPoints)
		{
			ATBPatrolPoint* Other = Weak.Get();
			if (IsValid(Other) && Other != StartPoint && Other->GetPatrolZone() == StartPoint->GetPatrolZone()) Candidates.Add(Other);
		}
		const FVector Origin = StartPoint->GetActorLocation();
		Candidates.Sort([&](const ATBPatrolPoint& A, const ATBPatrolPoint& B) { return FVector::DistSquared(Origin, A.GetActorLocation()) < FVector::DistSquared(Origin, B.GetActorLocation()); });
		Candidates.SetNum(FMath::Min(Candidates.Num(), 8));
		for (ATBPatrolPoint* Candidate : Candidates) BuildCandidates.Add(Candidate);
	}
	const TArray<FNavDataConfig>& Agents = Nav->GetSupportedAgents();
	if (BuildCandidates.IsEmpty() || AgentIndex >= Agents.Num())
	{
		++BuildIndex; AgentIndex = CandidateIndex = 0; BuildCandidates.Reset();
		return;
	}
	const int32 CurrentAgentIndex = AgentIndex;
	const FNavDataConfig& Agent = Agents[CurrentAgentIndex];
	ATBPatrolPoint* Other = BuildCandidates[CandidateIndex].Get();
	if (++CandidateIndex >= BuildCandidates.Num()) { CandidateIndex = 0; ++AgentIndex; }
	const FVector Origin = StartPoint->GetActorLocation();
	const ANavigationData* Data = Nav->GetNavDataForProps(Agent, Origin);
	if (!Data || !IsValid(Other)) return;
	auto& Locations = ProjectedLocations.FindOrAdd(Data).FindOrAdd(CurrentAgentIndex);
	const auto Project = [&](ATBPatrolPoint* Point) -> TOptional<FVector>
	{
		if (const auto* Cached = Locations.Find(Point)) return *Cached;
		const FVector Location = Point->GetActorLocation();
		FNavLocation Projected;
		TOptional<FVector> Result;
		// 원래 좌표로 이동하므로 크게 벗어난 투영은 사용하지 않는다.
		if (Nav->ProjectPointToNavigation(Location, Projected, Agent.DefaultQueryExtent, Data)
			&& FVector::DistSquared2D(Location, Projected.Location) <= FMath::Square(50.0))
		{
			Result = Projected.Location;
		}
		Locations.Add(Point, Result);
		return Result;
	};
	const TOptional<FVector> Start = Project(StartPoint);
	const TOptional<FVector> End = Project(Other);
	if (!Start || !End) return;

	const uint32 Generation = BuildGeneration;
	const FPathFindingQuery Query(StartPoint, *Data, *Start, *End);
	const auto Callback = FNavPathQueryDelegate::CreateWeakLambda(this,
		[this, Generation, From = MakeWeakObjectPtr(StartPoint), To = MakeWeakObjectPtr(Other),
			NavData = MakeWeakObjectPtr(Data)](uint32, ENavigationQueryResult::Type Result, FNavPathSharedPtr Path)
		{
			if (Generation != BuildGeneration) return;
			bPathQueryPending = false;
			if (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(GetWorld()))
			{
				RequestRebuild();
				return;
			}
			if (Result == ENavigationQueryResult::Success && Path.IsValid() && !Path->IsPartial()
				&& From.IsValid() && To.IsValid() && NavData.IsValid())
			{
				From->AddPatrolLink(NavData.Get(), To.Get());
			}
		});
	bPathQueryPending = Nav->FindPathAsync(Agent, Query, Callback, EPathFindingMode::Regular) != INVALID_NAVQUERYID;
}
void UTBPatrolPointSubsystem::RegisterPatrolPoint(ATBPatrolPoint* Point)
{
	if (!Point)
	{
		return;
	}
	
	PatrolPoints.Add(Point);
	RequestRebuild();
}

void UTBPatrolPointSubsystem::UnregisterPatrolPoint(ATBPatrolPoint* Point)
{
	PatrolPoints.Remove(Point);
	RequestRebuild();
}

ATBPatrolPoint* UTBPatrolPointSubsystem::FindPatrolPoint(const FVector& FromLocation, const FGameplayTag& Zone,
	float MaxDistance, const ATBPatrolPoint* ExcludePoint) const
{
	TArray<ATBPatrolPoint*> Candidates;
	
	const float MaxDistanceSq = MaxDistance * MaxDistance;
	
	for (const TWeakObjectPtr<ATBPatrolPoint>& WeakPoint : PatrolPoints)
	{
		ATBPatrolPoint* Point = WeakPoint.Get();
		
		if (!Point || Point == ExcludePoint)
		{
			continue;
		}
		
		if (Zone.IsValid() && !Point->GetPatrolZone().MatchesTagExact(Zone))
		{
			continue;
		}
		
		if (FVector::DistSquared(FromLocation, Point->GetActorLocation())>MaxDistanceSq)
		{
			continue;
		}
		
		Candidates.Add(Point);
	}
	
	if (Candidates.IsEmpty())
	{
		return nullptr;
	}
	
	return Candidates[FMath::RandRange(0,Candidates.Num()-1)];
}

