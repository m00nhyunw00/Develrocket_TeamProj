#pragma once

#include "Character/Monster/TBMonster.h"
#include "TBVampireHunter.generated.h"

class UTBHunterAnimationData;
class UTBGameplayAbility_VampireHunter_Dodge;
class UTBGameplayAbility_VampireHunter_Sword;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBVampireHunter : public ATBMonster
{
	GENERATED_BODY()

public:
	ATBVampireHunter(const FObjectInitializer& ObjectInitializer);
	const UTBHunterAnimationData* GetPhaseAnimationData(bool bSword) const;
	TSubclassOf<UGameplayAbility> GetDodgeAbilityClass() const;
	TSubclassOf<UGameplayAbility> GetSwordAbilityClass() const;

protected:
	virtual bool TryDodgeRangedAttack() override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Abilities")
	TSubclassOf<UTBGameplayAbility_VampireHunter_Dodge> DodgeAbilityClass;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Abilities")
	TSoftClassPtr<UTBGameplayAbility_VampireHunter_Sword> SwordAbilityClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTBHunterAnimationData> RifleAnimationData;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Animation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTBHunterAnimationData> SwordAnimationData;
};
