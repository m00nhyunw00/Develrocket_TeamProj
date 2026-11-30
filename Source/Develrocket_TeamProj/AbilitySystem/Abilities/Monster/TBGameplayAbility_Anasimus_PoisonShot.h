#pragma once

#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_MonsterSkill.h"
#include "TBGameplayAbility_Anasimus_PoisonShot.generated.h"

class ATBProjectile;
class UAnimSequenceBase;

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Anasimus_PoisonShot : public UTBGameplayAbility_MonsterSkill
{
    GENERATED_BODY()

public:
    UTBGameplayAbility_Anasimus_PoisonShot();
    virtual bool CanUseAgainst(const ATBMonster* Monster, const AActor* Target) const override;
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
    void FireFromNotify(const UAnimSequenceBase* Animation);

protected:
    virtual void OnActionCommitted() override;
    virtual bool ShouldWaitForMontageEnd() const override { return true; }

    UPROPERTY(EditDefaultsOnly, Category = "Poison Shot")
    TSubclassOf<ATBProjectile> ProjectileClass;

    UPROPERTY(EditDefaultsOnly, Category = "Poison Shot", meta = (ClampMin = "1"))
    float ShotDamage = 14.f;

    UPROPERTY(EditDefaultsOnly, Category = "Poison Shot")
    FName MuzzleSocket;

private:
    TWeakObjectPtr<AActor> ShotTarget;
    TWeakObjectPtr<USkeletalMeshComponent> ShotMesh;
    uint8 PreviousVisibilityTickOption = 0;
    bool bFireNotifyConsumed = false;
};
