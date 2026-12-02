#include "Character/Monster/TBVampireHunter.h"

#include "AbilitySystem/Abilities/Monster/VampireHunter/TBGameplayAbility_VampireHunter_Dodge.h"
#include "AbilitySystem/Abilities/Monster/VampireHunter/TBGameplayAbility_VampireHunter_Sword.h"
#include "AbilitySystemComponent.h"
#include "AI/AIControler/Monster/TBHunterAIController.h"
#include "Character/Monster/TBHunterAnimationData.h"
#include "UObject/ConstructorHelpers.h"

ATBVampireHunter::ATBVampireHunter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	MonsterBehavior = ETBMonsterBehavior::Hunter;
	AIControllerClass = ATBHunterAIController::StaticClass();
	static const ConstructorHelpers::FClassFinder<UTBGameplayAbility_VampireHunter_Dodge> DefaultDodge(
		TEXT("/Game/_Game/Blueprints/AbilitySystem/Monster/VampireHunter/GA_VH_Dodge"));
	DodgeAbilityClass = DefaultDodge.Class;
	SwordAbilityClass = TSoftClassPtr<UTBGameplayAbility_VampireHunter_Sword>(FSoftObjectPath(
		TEXT("/Game/_Game/Blueprints/AbilitySystem/Monster/VampireHunter/GA_VH_Sword.GA_VH_Sword_C")));
}

const UTBHunterAnimationData* ATBVampireHunter::GetPhaseAnimationData(bool bSword) const
{
	return bSword ? SwordAnimationData.Get() : RifleAnimationData.Get();
}

TSubclassOf<UGameplayAbility> ATBVampireHunter::GetDodgeAbilityClass() const
{
	return DodgeAbilityClass;
}

TSubclassOf<UGameplayAbility> ATBVampireHunter::GetSwordAbilityClass() const
{
	return SwordAbilityClass.LoadSynchronous();
}

bool ATBVampireHunter::TryDodgeRangedAttack()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	const FGameplayAbilitySpec* Spec = ASC && DodgeAbilityClass ? ASC->FindAbilitySpecFromClass(DodgeAbilityClass) : nullptr;
	const FGameplayAbilitySpecHandle Handle = Spec ? Spec->Handle : FGameplayAbilitySpecHandle();
	if (!Handle.IsValid() || !ASC->TryActivateAbility(Handle, false))
	{
		return false;
	}
	const FGameplayAbilitySpec* ActiveSpec = ASC->FindAbilitySpecFromHandle(Handle);
	return ActiveSpec && ActiveSpec->IsActive();
}
