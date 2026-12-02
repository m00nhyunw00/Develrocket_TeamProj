#include "AI/AIControler/Monster/TBHunterAIController.h"

#include "Character/Monster/TBMonster.h"
#include "Character/Player/TBPlayer.h"

bool ATBHunterAIController::CanTargetActor(const AActor& Actor) const
{
	const ATBMonster* Monster = Cast<ATBMonster>(&Actor);
	return &Actor != GetPawn() && (Actor.IsA<ATBPlayer>()
		|| (Monster && Monster->GetMonsterBehavior() != ETBMonsterBehavior::Hunter));
}
