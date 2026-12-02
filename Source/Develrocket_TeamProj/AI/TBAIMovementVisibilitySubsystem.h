#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TBAIMovementVisibilitySubsystem.generated.h"

class APlayerController;
class ACharacter;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBAIMovementVisibilitySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void UpdateReport(APlayerController* Viewer, const TArray<AActor*>& VisibleActors, bool bComplete);
	void RestoreMovementTick(ACharacter& Character);
	void RegisterCharacter(ACharacter& Character) { Characters.Add(&Character); }
	void UnregisterCharacter(ACharacter& Character) { Characters.Remove(&Character); }
	const TSet<TWeakObjectPtr<ACharacter>>& GetCharacters() const { return Characters; }

private:
	struct FViewerReport
	{
		double Time = 0.0;
		bool bComplete = false;
		TSet<TWeakObjectPtr<AActor>> VisibleActors;
	};
	void UpdateMovementIntervals();
	TMap<TWeakObjectPtr<APlayerController>, FViewerReport> Reports;
	TMap<TWeakObjectPtr<ACharacter>, float> ThrottledCharacters;
	FTimerHandle UpdateTimer;
	TSet<TWeakObjectPtr<ACharacter>> Characters;
};
