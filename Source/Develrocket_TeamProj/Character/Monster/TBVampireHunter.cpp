#include "Character/Monster/TBVampireHunter.h"

#include "AbilitySystem/Abilities/Monster/VampireHunter/TBGameplayAbility_VampireHunter_Dodge.h"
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
}

const UTBHunterAnimationData* ATBVampireHunter::GetPhaseAnimationData(bool bSword) const
{
	return bSword ? SwordAnimationData.Get() : RifleAnimationData.Get();
}

TSubclassOf<UGameplayAbility> ATBVampireHunter::GetDodgeAbilityClass() const
{
	return DodgeAbilityClass;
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
