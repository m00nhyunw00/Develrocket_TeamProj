#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Action.h"
#include "TimerManager.h"
#include "TBGameplayAbility_Empower.generated.h"

class UGameplayEffect;
struct FGameplayEffectRemovalInfo;

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Empower : public UTBGameplayAbility_Action
{
    GENERATED_BODY()

public:
    UTBGameplayAbility_Empower();

    virtual void ActivateAbility(
        FGameplayAbilitySpecHandle Handle,
        const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo,
        const FGameplayEventData* TriggerEventData) override;

    virtual void EndAbility(
        FGameplayAbilitySpecHandle Handle,
        const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo,
        bool bReplicateEndAbility,
        bool bWasCancelled) override;

    virtual bool CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

    // On 시점의 기본 Commit에서는 쿨다운 적용 제외
    virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const override;

    // 활성 강화의 피해 감소율
    float GetDamageReduction() const;

    // 강화 상태를 유지하며 이번 공격 피해량에 배율 반영
    bool ConsumeForAttack(float& InOutDamage);

protected:
    UPROPERTY(EditDefaultsOnly, Category = "Empower")
    TSubclassOf<UGameplayEffect> BuffEffectClass;

    // On 이후 매초 적용하는 혈액 유지 비용
    UPROPERTY(EditDefaultsOnly, Category = "Empower|Cost")
    TSubclassOf<UGameplayEffect> PeriodicCostEffectClass;

    UPROPERTY(EditDefaultsOnly, Category = "Empower", meta = (ClampMin = "0.0"))
    float InitialSpeedBonus = 0.3f;

    UPROPERTY(EditDefaultsOnly, Category = "Empower", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float InitialDamageReduction = 0.3f;

    UPROPERTY(EditDefaultsOnly, Category = "Empower", meta = (ClampMin = "1.0"))
    float AttackDamageMultiplier = 2.0f;

    virtual bool ShouldWaitForMontageEnd() const override
    {
        return false;
    }

private:
    FActiveGameplayEffectHandle BuffHandle;
    FTimerHandle CostTimer;

    // 실제 강화가 시작된 경우에만 종료 쿨다운을 한 번 적용
    bool bCooldownPendingOnEnd = false;

    bool HasValidConfiguration() const;
    bool HasActiveBuff() const;
    void ApplyPeriodicCost();
    void OnBuffRemoved(const FGameplayEffectRemovalInfo& RemovalInfo);

    UFUNCTION()
    void OnInterrupted();
};
