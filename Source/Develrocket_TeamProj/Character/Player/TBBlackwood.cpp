#include "Character/Player/TBBlackwood.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "TBGameplayTags.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Empower.h"

ATBBlackwood::ATBBlackwood(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
}

void ATBBlackwood::StartPrimaryAttack()
{
	if (!IsLocallyControlled() || IsActionBlocked())
	{
		return;
	}

	if (UTBAbilitySystemComponent* ASC = GetTBAbilitySystemComponent())
	{
		// 제어 능력 먼저 시작, 최초 한 발에서 기존 공격 전환 판정
		ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_AutoFire, false);
	}
}

void ATBBlackwood::StopPrimaryAttack()
{
	// 행동 제한 중에도 WaitInputRelease에 해제 전달
	ReleaseAbilityInput(TBGameplayTags::Ability_Combat_AutoFire);
}

UTBGameplayAbility_Empower* ATBBlackwood::GetActiveEmpower() const
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();

	if (!IsValid(ASC))
	{
		return nullptr;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		auto* Ability = Cast<UTBGameplayAbility_Empower>(Spec.GetPrimaryInstance());

		if (Ability && Ability->IsActive())
		{
			return Ability;
		}
	}

	return nullptr;
}

bool ATBBlackwood::ConsumeAttackEnhancement(const FGameplayTag& AttackId, float& InOutDamage)
{
	if (!HasAuthority() || (AttackId != TBGameplayTags::Ability_Combat_PrimaryAttack && AttackId != TBGameplayTags::Ability_Combat_Melee))
	{
		return false;
	}

	if (UTBGameplayAbility_Empower* Empower = GetActiveEmpower())
	{
		return Empower->ConsumeForAttack(InOutDamage);
	}

	return false;
}

float ATBBlackwood::ModifyIncomingAttackDamage(float Damage) const
{
	const float BaseDamage = Super::ModifyIncomingAttackDamage(Damage);

	if (const UTBGameplayAbility_Empower* Empower = GetActiveEmpower())
	{
		const float Reduction = FMath::Clamp(Empower->GetDamageReduction(), 0.0f, 1.0f);

		return BaseDamage * (1.0f - Reduction);
	}

	return BaseDamage;
}
