#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Empower.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayTag.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "Character/Player/TBPlayer.h"
#include "Components/TBStealthComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "TBGameplayTags.h"

namespace
{
    // 비용은 Blood의 단일 음수 Scalable Float Modifier로 제한
    bool IsBloodCostEffect(const UGameplayEffect* Effect)
    {
        if (!Effect || Effect->DurationPolicy != EGameplayEffectDurationType::Instant
            || Effect->Modifiers.Num() != 1 || !Effect->Executions.IsEmpty())
        {
            return false;
        }

        const FGameplayModifierInfo& Modifier = Effect->Modifiers[0];
        return Modifier.Attribute == UTBAttributeSetBase::GetBloodAttribute()
            && Modifier.ModifierOp == EGameplayModOp::AddBase
            && Modifier.ModifierMagnitude.GetMagnitudeCalculationType() == EGameplayEffectMagnitudeCalculation::ScalableFloat;
    }

    bool GetBloodCostDelta(const FGameplayEffectSpecHandle& Spec, float& OutDelta)
    {
        if (!Spec.IsValid() || !IsBloodCostEffect(Spec.Data->Def))
        {
            return false;
        }

        Spec.Data->CalculateModifierMagnitudes();
        OutDelta = Spec.Data->GetModifierMagnitude(0);
        return FMath::IsFinite(OutDelta) && OutDelta <= 0.0f;
    }
}

UTBGameplayAbility_Empower::UTBGameplayAbility_Empower()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

    SetAssetTags(FGameplayTagContainer(
        TBGameplayTags::Ability_Combat_Skill2));

    ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Draining);
}

void UTBGameplayAbility_Empower::ActivateAbility(
    FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    if (!ActorInfo || !ActorInfo->IsNetAuthority() || !ActorInfo->AbilitySystemComponent.IsValid()
        || !GetWorld() || !HasValidConfiguration())
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 시작 비용 적용 전 강화 GE 생성 확인
    FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(BuffEffectClass, GetAbilityLevel());
    if (!Spec.IsValid())
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

    if (!IsActive())
    {
        return;
    }

    UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
    Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_MoveSpeedBonus, InitialSpeedBonus);
    const FActiveGameplayEffectHandle AppliedBuff = ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);

    // 효과 적용 콜백에서 먼저 종료된 경우 남은 버프 회수
    if (!IsActive())
    {
        if (IsValid(ASC) && AppliedBuff.IsValid()) ASC->RemoveActiveGameplayEffect(AppliedBuff);
        return;
    }

    BuffHandle = AppliedBuff;

    if (!HasActiveBuff())
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    bCooldownPendingOnEnd = true;

    if (ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo()))
    {
        if (UTBStealthComponent* Stealth = Player->GetStealthComponent()) Stealth->NotifyActionStarted(this);
    }

    if (!IsActive())
    {
        return;
    }

    if (auto* RemovedDelegate = ASC->OnGameplayEffectRemoved_InfoDelegate(BuffHandle))
    {
        RemovedDelegate->AddUObject(this, &ThisClass::OnBuffRemoved);
    }

    // 시작 비용과 분리하여 On 1초 후부터 매초 유지 비용 적용
    GetWorld()->GetTimerManager().SetTimer(CostTimer, this, &ThisClass::ApplyPeriodicCost, 1.0f, true, 1.0f);

    const FGameplayTag InterruptTags[] = {
        TBGameplayTags::State_Dead,
        TBGameplayTags::State_Stunned,
        TBGameplayTags::State_Draining
    };

    for (const FGameplayTag& Tag : InterruptTags)
    {
        if (!IsActive())
        {
            return;
        }

        auto* Task = UAbilityTask_WaitGameplayTagAdded::WaitGameplayTagAdd(this, Tag, nullptr, true);

        Task->Added.AddDynamic(this, &ThisClass::OnInterrupted);
        Task->ReadyForActivation();
    }
}

bool UTBGameplayAbility_Empower::HasValidConfiguration() const
{
    const UGameplayEffect* Buff = BuffEffectClass ? BuffEffectClass.GetDefaultObject() : nullptr;
    const UGameplayEffect* PeriodicCost = PeriodicCostEffectClass ? PeriodicCostEffectClass.GetDefaultObject() : nullptr;
    const UGameplayEffect* Cooldown = GetCooldownGameplayEffect();
    return bCommitOnActivate && Buff && Buff->DurationPolicy == EGameplayEffectDurationType::Infinite
        && Cooldown && Cooldown->DurationPolicy == EGameplayEffectDurationType::HasDuration
        && Cooldown->GetGrantedTags().HasTagExact(TBGameplayTags::Cooldown_Skill2)
        && IsBloodCostEffect(GetCostGameplayEffect()) && IsBloodCostEffect(PeriodicCost)
        && FMath::IsFinite(InitialSpeedBonus) && InitialSpeedBonus >= 0.0f
        && FMath::IsFinite(InitialDamageReduction) && InitialDamageReduction >= 0.0f && InitialDamageReduction <= 1.0f
        && FMath::IsFinite(AttackDamageMultiplier) && AttackDamageMultiplier >= 1.0f;
}

void UTBGameplayAbility_Empower::ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
    // Commit의 비용·재사용 가능 검사는 유지하고, 쿨다운은 Off 시점에 별도로 적용
}

bool UTBGameplayAbility_Empower::CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
    UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
    if (!IsValid(ASC) || !HasValidConfiguration())
    {
        return false;
    }

    const float Level = GetAbilityLevel(Handle, ActorInfo);
    const FGameplayEffectContextHandle Context = MakeEffectContext(Handle, ActorInfo);
    const FGameplayEffectSpecHandle InitialCostSpec = ASC->MakeOutgoingSpec(GetCostGameplayEffect()->GetClass(), Level, Context);
    const FGameplayEffectSpecHandle PeriodicCostSpec = ASC->MakeOutgoingSpec(PeriodicCostEffectClass, Level, Context);
    float InitialDelta = 0.0f;
    float PeriodicDelta = 0.0f;
    if (!GetBloodCostDelta(InitialCostSpec, InitialDelta) || !GetBloodCostDelta(PeriodicCostSpec, PeriodicDelta))
    {
        return false;
    }

    // 로비의 혈액 비용 면제는 보유량 검사에도 동일하게 적용
    if (ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
    {
        return true;
    }

    if (!Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags))
    {
        return false;
    }

    // 시작 비용으로 혈액이 고갈되는 발동 제외
    const float CurrentBlood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
    return FMath::IsFinite(CurrentBlood) && CurrentBlood + InitialDelta >= 1.0f;
}

bool UTBGameplayAbility_Empower::HasActiveBuff() const
{
    const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    return IsActive() && IsValid(ASC) && BuffHandle.IsValid()
        && ASC->GetActiveGameplayEffect(BuffHandle) != nullptr;
}

float UTBGameplayAbility_Empower::GetDamageReduction() const
{
    return HasActiveBuff() ? InitialDamageReduction : 0.0f;
}

void UTBGameplayAbility_Empower::ApplyPeriodicCost()
{
    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!IsActive() || !CurrentActorInfo || !CurrentActorInfo->IsNetAuthority())
    {
        return;
    }

    if (!IsValid(ASC) || !HasActiveBuff() || ASC->GetAvatarActor() != GetAvatarActorFromActorInfo())
    {
        OnInterrupted();
        return;
    }

    // 로비에서는 유지 비용과 혈액 부족에 의한 자동 해제 제외
    if (ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
    {
        return;
    }

    const FGameplayEffectSpecHandle CostSpec = MakeOutgoingGameplayEffectSpec(PeriodicCostEffectClass, GetAbilityLevel());
    float BloodDelta = 0.0f;
    const float CurrentBlood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
    if (!GetBloodCostDelta(CostSpec, BloodDelta) || !FMath::IsFinite(CurrentBlood)
        || CurrentBlood + BloodDelta < 1.0f)
    {
        OnInterrupted();
        return;
    }

    // 평가한 동일 Spec 적용, 시작 비용과 쿨다운 재적용 방지
    const FActiveGameplayEffectHandle Result = ApplyGameplayEffectSpecToOwner(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, CostSpec);
    if (!Result.WasSuccessfullyApplied() && IsActive())
    {
        OnInterrupted();
    }
}

bool UTBGameplayAbility_Empower::ConsumeForAttack(float& InOutDamage)
{
    if (!CurrentActorInfo || !CurrentActorInfo->IsNetAuthority()
        || !HasActiveBuff()
        || !FMath::IsFinite(InOutDamage) || InOutDamage <= 0.0f)
    {
        return false;
    }

    const float EnhancedDamage = InOutDamage * AttackDamageMultiplier;

    if (!FMath::IsFinite(EnhancedDamage))
    {
        return false;
    }

    // 강화는 유지하고 이번 공격에 사용할 피해량만 확정
    InOutDamage = EnhancedDamage;

    return true;
}

void UTBGameplayAbility_Empower::OnBuffRemoved(const FGameplayEffectRemovalInfo& RemovalInfo)
{
    if (IsActive())
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo,true, false);
    }
}

void UTBGameplayAbility_Empower::OnInterrupted()
{
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo,true, true);
}

void UTBGameplayAbility_Empower::EndAbility(
    FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility,
    bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo))
    {
        return;
    }

    // 수동 Off·혈액 부족·상태 이상 종료 모두 동일한 재사용 대기 적용
    const bool bApplyEndCooldown = bCooldownPendingOnEnd;
    bCooldownPendingOnEnd = false;
    if (bApplyEndCooldown && ActorInfo && ActorInfo->IsNetAuthority())
    {
        Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
    }

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(CostTimer);
    }

    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    const FActiveGameplayEffectHandle EffectToRemove = BuffHandle;
    BuffHandle.Invalidate();

    if (IsValid(ASC) && EffectToRemove.IsValid())
    {
        // 직접 제거할 때 종료 콜백의 재진입 방지
        if (auto* RemovedDelegate = ASC->OnGameplayEffectRemoved_InfoDelegate(EffectToRemove))
        {
            RemovedDelegate->RemoveAll(this);
        }

        ASC->RemoveActiveGameplayEffect(EffectToRemove);
    }

    Super::EndAbility(Handle, ActorInfo, ActivationInfo,bReplicateEndAbility, bWasCancelled);
}
