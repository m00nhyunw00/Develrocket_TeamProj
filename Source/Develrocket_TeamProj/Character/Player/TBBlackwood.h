#pragma once

#include "CoreMinimal.h"
#include "Character/Player/TBPlayer.h"
#include "TBBlackwood.generated.h"

class UTBGameplayAbility_Empower;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBBlackwood : public ATBPlayer
{
	GENERATED_BODY()

public:
	ATBBlackwood(const FObjectInitializer& ObjectInitializer);

	// 연사 제어 어빌리티에 기본 공격 누름·해제 전달
	virtual void StartPrimaryAttack() override;
	virtual void StopPrimaryAttack() override;
	
	virtual bool ConsumeAttackEnhancement(const FGameplayTag& AttackId, float& InOutDamage) override;

protected:
	virtual float ModifyIncomingAttackDamage(float Damage) const override;

private:
	UTBGameplayAbility_Empower* GetActiveEmpower() const;
};
