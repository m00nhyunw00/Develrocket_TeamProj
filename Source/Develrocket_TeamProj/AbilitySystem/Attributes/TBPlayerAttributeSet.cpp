#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"

#include "AbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"
#include "TBGameplayTags.h"

UTBPlayerAttributeSet::UTBPlayerAttributeSet()
{
	InitMaxLoadedBlood(20.0f);
	InitLoadedBlood(20.0f);
	InitAmmoAtLastReload(20.0f);
	InitMoveSpeedBonus(0.0f);
}

void UTBPlayerAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 다른 클라이언트가 머리 위 HP 바를 갱신할 수 있도록 Blood를 복제한다.
	RESET_REPLIFETIME_CONDITION(UTBAttributeSetBase, Blood, COND_None);
	RESET_REPLIFETIME_CONDITION(UTBAttributeSetBase, MaxBlood, COND_None);

	DOREPLIFETIME_CONDITION_NOTIFY(UTBPlayerAttributeSet, LoadedBlood,COND_OwnerOnly, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTBPlayerAttributeSet, MaxLoadedBlood, COND_OwnerOnly, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTBPlayerAttributeSet, AmmoAtLastReload, COND_OwnerOnly, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTBPlayerAttributeSet, MoveSpeedBonus, COND_None, REPNOTIFY_Always);
}

bool UTBPlayerAttributeSet::PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data)
{
	if (!Super::PreGameplayEffectExecute(Data))
	{
		return false;
	}

	// 로비: 혈액 감소 수정자만 건너뜀 (같은 GE의 다른 수정자, 예: 재장전의 탄창 충전은 그대로 적용)
	const bool bReducesBlood = Data.EvaluatedData.Attribute == GetBloodAttribute() && Data.EvaluatedData.Magnitude < 0.0f;
	if (bReducesBlood && Data.Target.HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
	{
		return false;
	}

	return true;
}

void UTBPlayerAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	const FGameplayAttribute& Attribute = Data.EvaluatedData.Attribute;

	// 탄창 용량 감소 시 현재 장전량도 제한
	if (Attribute == GetLoadedBloodAttribute() || Attribute == GetMaxLoadedBloodAttribute())
	{
		SetMaxLoadedBlood(FMath::Max(0.0f, GetMaxLoadedBlood()));

		SetLoadedBlood(FMath::Clamp(GetLoadedBlood(), 0.0f, GetMaxLoadedBlood()));
	}
}

void UTBPlayerAttributeSet::ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::ClampAttribute(Attribute, NewValue);

	// 플레이어 전용 탄약 속성 제한
	if (Attribute == GetLoadedBloodAttribute())
	{
		NewValue = FMath::Clamp(NewValue,0.0f, FMath::Max(0.0f, GetMaxLoadedBlood()));
	}
	else if (Attribute == GetMaxLoadedBloodAttribute())
	{
		NewValue = FMath::Max(0.0f, NewValue);
	}
}

void UTBPlayerAttributeSet::OnRep_LoadedBlood(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTBPlayerAttributeSet, LoadedBlood, OldValue);
}

void UTBPlayerAttributeSet::OnRep_MaxLoadedBlood(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTBPlayerAttributeSet, MaxLoadedBlood, OldValue);
}

void UTBPlayerAttributeSet::OnRep_AmmoAtLastReload(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTBPlayerAttributeSet, AmmoAtLastReload, OldValue);
}

void UTBPlayerAttributeSet::OnRep_MoveSpeedBonus(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTBPlayerAttributeSet, MoveSpeedBonus, OldValue);
}
