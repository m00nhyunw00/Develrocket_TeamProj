#pragma once

#include "Character/Monster/TBMonster.h"
#include "TBVampireHunter.generated.h"

class UTBHunterAnimationData;
class UTBGameplayAbility_VampireHunter_Dodge;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBVampireHunter : public ATBMonster
{
	GENERATED_BODY()

public:
	ATBVampireHunter(const FObjectInitializer& ObjectInitializer);
	const UTBHunterAnimationData* GetPhaseAnimationData(bool bSword) const;
	TSubclassOf<UGameplayAbility> GetDodgeAbilityClass() const;

protected:
	virtual bool TryDodgeRangedAttack() override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Abilities")
	TSubclassOf<UTBGameplayAbility_VampireHunter_Dodge> DodgeAbilityClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTBHunterAnimationData> RifleAnimationData;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTBHunterAnimationData> SwordAnimationData;
};
