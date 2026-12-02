#include "AI/TBAIMovementVisibilitySubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Character/Monster/TBMonster.h"
#include "Character/Human/TBCitizen.h"
#include "Components/TBMonsterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace
{
	constexpr float OffscreenMovementInterval = 2.0f;
}

void UTBAIMovementVisibilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* World = GetWorld(); World && World->GetNetMode() != NM_Client)
		World->GetTimerManager().SetTimer(UpdateTimer, this, &ThisClass::UpdateMovementIntervals, 0.1f, true);
}

void UTBAIMovementVisibilitySubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(UpdateTimer);
	for (const auto& Entry : ThrottledCharacters)
	{
		if (ACharacter* Character = Entry.Key.Get())
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
				Movement->SetComponentTickIntervalAndCooldown(Entry.Value);
		}
	}
	ThrottledCharacters.Reset();
	Super::Deinitialize();
}

void UTBAIMovementVisibilitySubsystem::UpdateReport(APlayerController* Viewer, const TArray<AActor*>& VisibleActors, bool bComplete)
{
	if (!IsValid(Viewer) || !GetWorld()) return;
	FViewerReport& Report = Reports.FindOrAdd(Viewer);
	Report.Time = GetWorld()->GetTimeSeconds();
	Report.bComplete = bComplete;
	Report.VisibleActors.Reset();
	if (!bComplete || VisibleActors.Num() > 256) { Report.bComplete = false; return; }
	for (AActor* Actor : VisibleActors)
	{
		if (!IsValid(Actor) || (!Actor->IsA<ATBMonster>() && !Actor->IsA<ATBCitizen>()))
		{
			Report.bComplete = false;
			Report.VisibleActors.Reset();
			return;
		}
		Report.VisibleActors.Add(Actor);
	}
}

void UTBAIMovementVisibilitySubsystem::RestoreMovementTick(ACharacter& Character)
{
	float PreviousInterval;
	if (ThrottledCharacters.RemoveAndCopyValue(&Character, PreviousInterval))
	{
		if (UCharacterMovementComponent* Movement = Character.GetCharacterMovement())
			Movement->SetComponentTickIntervalAndCooldown(PreviousInterval);
	}
}

void UTBAIMovementVisibilitySubsystem::UpdateMovementIntervals()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(AI_ApplyVisibility);
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client) return;
	TArray<const FViewerReport*> Viewers;
	bool bAllReportsValid = true;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC)) continue;
		const FViewerReport* Report = Reports.Find(PC);
		if (!Report || !Report->bComplete || World->GetTimeSeconds() - Report->Time > 0.8) { bAllReportsValid = false; break; }
		Viewers.Add(Report);
	}
	if (Viewers.IsEmpty()) bAllReportsValid = false;
	if (!bAllReportsValid)
	{
		// 보고가 없을 때는 이미 조정된 이동 컴포넌트만 복구한다.
		for (auto It = ThrottledCharacters.CreateIterator(); It; ++It)
		{
			if (ACharacter* Character = It.Key().Get())
			{
				if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
				{
					Movement->SetComponentTickIntervalAndCooldown(It.Value());
				}
			}
			It.RemoveCurrent();
		}
		for (auto It = Reports.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
		return;
	}
	for (const TWeakObjectPtr<ACharacter>& Entry : Characters)
	{
		ACharacter* Character = Entry.Get();
		if (!Character) continue;
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (!Movement) continue;
		const auto* MonsterMovement = Cast<UTBMonsterMovementComponent>(Movement);
		if (Movement->HasRootMotionSources() || (MonsterMovement && MonsterMovement->HasActiveSkillMovement()))
		{
			RestoreMovementTick(*Character);
			continue;
		}
		bool bVisible = Character->IsHidden();
		if (!bVisible) for (const FViewerReport* Report : Viewers) if (Report->VisibleActors.Contains(Character)) { bVisible = true; break; }
		const bool bThrottled = ThrottledCharacters.Contains(Character);
		if (!bVisible && !bThrottled && Movement->GetComponentTickInterval() < OffscreenMovementInterval)
		{
			ThrottledCharacters.Add(Character, Movement->GetComponentTickInterval());
			Movement->SetComponentTickIntervalAndCooldown(OffscreenMovementInterval);
		}
		else if (bVisible && bThrottled)
		{
			RestoreMovementTick(*Character);
		}
	}
	for (auto It = ThrottledCharacters.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = Reports.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
}
