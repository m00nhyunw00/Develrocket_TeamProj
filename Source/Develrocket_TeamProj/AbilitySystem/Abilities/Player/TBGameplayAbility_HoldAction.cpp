#include "AbilitySystem/Abilities/Player/TBGameplayAbility_HoldAction.h"

#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayTag.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "Character/Player/TBPlayer.h"
#include "Components/TBStealthComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "TBGameplayTags.h"

UTBGameplayAbility_HoldAction::UTBGameplayAbility_HoldAction()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

    ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Draining);
}

void UTBGameplayAbility_HoldAction::ActivateAbility(
    FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;

    const UGameplayEffect* StateEffect = StateEffectClass ? StateEffectClass.GetDefaultObject() : nullptr;

    const UGameplayEffect* CostEffect = PeriodicCostEffectClass
        ? PeriodicCostEffectClass.GetDefaultObject()
        : nullptr;

    if (!IsValid(ASC) || !GetWorld() || (bRequireStateEffect && !StateEffect)
        || (StateEffect && StateEffect->DurationPolicy != EGameplayEffectDurationType::Infinite)
        || (CostEffect && CostEffect->DurationPolicy != EGameplayEffectDurationType::Instant))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    if ((bApplyPeriodicCostOnActivate && !CheckCost(Handle, ActorInfo))
        || (!bApplyPeriodicCostOnActivate && CostEffect && ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) <= 1.0f))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

    if (!IsActive())
    {
        return;
    }

    // 상태 효과가 있는 유지 능력만 소유 클라이언트 예측 적용 및 서버 확정
    if (StateEffect)
    {
        const FActiveGameplayEffectHandle AppliedState = ApplyGameplayEffectToOwner(Handle, ActorInfo, ActivationInfo, StateEffect, GetAbilityLevel());

        // 상태 적용 콜백에서 먼저 종료된 실행의 잔여 효과 회수
        if (!IsActive())
        {
            if (IsValid(ASC) && AppliedState.IsValid()) ASC->RemoveActiveGameplayEffect(AppliedState);
            return;
        }

        StateEffectHandle = AppliedState;

        if (!StateEffectHandle.IsValid())
        {
            EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
            return;
        }
    }

    // 옵션을 사용한 능력만 서버에서 첫 유지 비용을 즉시 적용
    if (bApplyPeriodicCostOnActivate && ActorInfo->IsNetAuthority())
    {
        ApplyPeriodicCost();
        if (!IsActive())
        {
            return;
        }
    }

    if (ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo()); Player && ShouldNotifyActionStarted())
    {
        if (UTBStealthComponent* Stealth = Player->GetStealthComponent()) Stealth->NotifyActionStarted(this);
    }

    if (!IsActive())
    {
        return;
    }

    // 반복 자원 소모는 서버에서만 실행
    if (CostEffect && ActorInfo->IsNetAuthority())
    {
        GetWorld()->GetTimerManager().SetTimer(CostTimer, this, &ThisClass::ApplyPeriodicCost, 1.0f, true, 1.0f);
    }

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

    if (!IsActive())
    {
        return;
    }

    auto* ReleaseTask = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);

    ReleaseTask->OnRelease.AddDynamic(this, &ThisClass::OnInputReleased);
    ReleaseTask->ReadyForActivation();
}

bool UTBGameplayAbility_HoldAction::BuildPeriodicBloodCostSpec(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayEffectSpecHandle& OutSpec, float& OutBloodDelta) const
{
    UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
    const UGameplayEffect* CostEffect = PeriodicCostEffectClass ? PeriodicCostEffectClass.GetDefaultObject() : nullptr;
    if (!IsValid(ASC) || !CostEffect || CostEffect->DurationPolicy != EGameplayEffectDurationType::Instant
        || CostEffect->Modifiers.Num() != 1 || !CostEffect->Executions.IsEmpty())
    {
        return false;
    }

    const FGameplayModifierInfo& Modifier = CostEffect->Modifiers[0];
    if (Modifier.Attribute != UTBAttributeSetBase::GetBloodAttribute()
        || Modifier.ModifierOp != EGameplayModOp::AddBase
        || Modifier.ModifierMagnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::ScalableFloat)
    {
        return false;
    }

    OutSpec = ASC->MakeOutgoingSpec(PeriodicCostEffectClass, GetAbilityLevel(Handle, ActorInfo), MakeEffectContext(Handle, ActorInfo));
    if (!OutSpec.IsValid())
    {
        return false;
    }

    OutSpec.Data->CalculateModifierMagnitudes();
    OutBloodDelta = OutSpec.Data->GetModifierMagnitude(0);
    return FMath::IsFinite(OutBloodDelta) && OutBloodDelta <= 0.0f;
}

bool UTBGameplayAbility_HoldAction::CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
    // 옵션을 사용하지 않는 조준·다른 캐릭터의 능력은 기존 비용 정책 유지
    if (!bApplyPeriodicCostOnActivate)
    {
        return Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
    }

    FGameplayEffectSpecHandle CostSpec;
    float BloodDelta = 0.0f;
    if (!BuildPeriodicBloodCostSpec(Handle, ActorInfo, CostSpec, BloodDelta))
    {
        return false;
    }

    const UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
    if (ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
    {
        return true;
    }

    const float CurrentBlood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
    return Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags)
        && FMath::IsFinite(CurrentBlood) && CurrentBlood + BloodDelta >= 1.0f;
}

void UTBGameplayAbility_HoldAction::ApplyPeriodicCost()
{
    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();

    if (!IsActive() || !CurrentActorInfo || !CurrentActorInfo->IsNetAuthority() || !IsValid(ASC))
    {
        return;
    }

    if (bApplyPeriodicCostOnActivate)
    {
        // 로비에서는 즉시·유지 비용과 혈액 부족에 의한 중단 모두 제외
        if (ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
        {
            return;
        }

        FGameplayEffectSpecHandle CostSpec;
        float BloodDelta = 0.0f;
        const float CurrentBlood = ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
        if (!BuildPeriodicBloodCostSpec(CurrentSpecHandle, CurrentActorInfo, CostSpec, BloodDelta)
            || !FMath::IsFinite(CurrentBlood) || CurrentBlood + BloodDelta < 1.0f)
        {
            OnInterrupted();
            return;
        }

        const FActiveGameplayEffectHandle Result = ApplyGameplayEffectSpecToOwner(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, CostSpec);
        if (!Result.WasSuccessfullyApplied() && IsActive())
        {
            OnInterrupted();
        }
        return;
    }

    if (ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) <= 1.0f)
    {
        OnInterrupted();
        return;
    }

    const FActiveGameplayEffectHandle Result = ApplyGameplayEffectToOwner(
        CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo,
        PeriodicCostEffectClass.GetDefaultObject(), GetAbilityLevel());

    if (!Result.WasSuccessfullyApplied() || ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) <= 1.0f)
    {
        if (IsActive())
        {
            OnInterrupted();
        }
    }
}

void UTBGameplayAbility_HoldAction::OnInputReleased(float TimeHeld)
{
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo,true, false);
}

void UTBGameplayAbility_HoldAction::OnInterrupted()
{
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo,true, true);
}

void UTBGameplayAbility_HoldAction::EndAbility(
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

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(CostTimer);
    }

    // 제거 콜백이 재진입해도 같은 효과를 다시 제거하지 않도록 선행 무효화
    const FActiveGameplayEffectHandle StateToRemove = StateEffectHandle;
    StateEffectHandle.Invalidate();
    if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        if (StateToRemove.IsValid())
        {
            ASC->RemoveActiveGameplayEffect(StateToRemove);
        }
    }

    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
