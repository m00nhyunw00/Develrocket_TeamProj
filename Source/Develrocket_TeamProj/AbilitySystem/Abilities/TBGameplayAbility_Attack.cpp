#include "AbilitySystem/Abilities/TBGameplayAbility_Attack.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/TBCharacterBase.h"
#include "Character/Player/TBPlayer.h"
#include "Character/Monster/TBMonster.h"
#include "Character/Human/TBCitizen.h"
#include "Framework/TBPlayerState.h"
#include "GameplayEffect.h"
#include "Interface/TBHitInterface.h"
#include "TBGameplayTags.h"

UTBGameplayAbility_Attack::UTBGameplayAbility_Attack()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

    bCommitOnActivate = true;

    ActivationBlockedTags.AddTag(TBGameplayTags::State_Combat);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Draining);

    AllowedTargetClasses = {
        ATBPlayer::StaticClass(),
        ATBMonster::StaticClass(),
        ATBCitizen::StaticClass()
    };
}

bool UTBGameplayAbility_Attack::IsAllowedDamageHit(ATBCharacterBase* Attacker, UAbilitySystemComponent* ExpectedSourceASC, const FHitResult& HitResult, float Damage, const TArray<TSubclassOf<AActor>>& TargetClasses, bool bRequireUnblockedAttacker)
{
    AActor* Target = HitResult.GetActor();

    if (!FMath::IsFinite(Damage) || Damage <= 0.0f || !IsValid(Attacker) || !Attacker->HasAuthority() || !IsValid(Target) || Target == Attacker || !Target->Implements<UTBHitInterface>())
    {
        return false;
    }

    UAbilitySystemComponent* SourceASC = Attacker->GetAbilitySystemComponent();

    if (!IsValid(SourceASC) || SourceASC != ExpectedSourceASC || SourceASC->GetAvatarActor() != Attacker || SourceASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead))
    {
        return false;
    }

    if (bRequireUnblockedAttacker && Attacker->IsActionBlocked())
    {
        return false;
    }

    const bool bAllowedTarget = TargetClasses.ContainsByPredicate(
        [Target](const TSubclassOf<AActor>& TargetClass)
        {
            return TargetClass.Get() && Target->IsA(TargetClass.Get());
        });

    if (!bAllowedTarget)
    {
        return false;
    }

    UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);

    return IsValid(TargetASC) && TargetASC->GetAvatarActor() == Target && !TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead) && !TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable);
}

void UTBGameplayAbility_Attack::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    bAttackActionCompleted = false;
    CurrentAttackDamage = 0.0f;
    bCurrentAttackEnhanced = false;

    ATBCharacterBase* Attacker = ActorInfo ? Cast<ATBCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;

    if (!IsValid(Attacker) || Attacker->IsActionBlocked() || !AttackId.IsValid() || !GetAssetTags().HasTagExact(AttackId) || AllowedTargetClasses.IsEmpty() || !bCommitOnActivate)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 기존 플레이어 기본 공격의 쿨다운 정책을 선택한 경우 검증
    if (bUsePlayerPrimaryAttackCooldown)
    {
        const ATBPlayerState* PS = Cast<ATBPlayerState>(ActorInfo->OwnerActor.Get());

        const float Interval = PS ? PS->GetPrimaryAttackInterval() : 0.0f;

        const TSubclassOf<UGameplayEffect> EffectClass = PS ? PS->GetPrimaryAttackCooldownEffectClass() : nullptr;

        const UGameplayEffect* Effect = EffectClass ? EffectClass.GetDefaultObject() : nullptr;

        if (AttackId != TBGameplayTags::Ability_Combat_PrimaryAttack || !IsValid(PS) || !FMath::IsFinite(Interval) || Interval <= 0.0f || !Effect || Effect->DurationPolicy != EGameplayEffectDurationType::HasDuration || !Effect->GetGrantedTags().HasTagExact(TBGameplayTags::Cooldown_PrimaryAttack))
        {
            EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
            return;
        }
    }

    // 기능별 피해량을 서버에서 한 번 조회하여 이번 실행에 보관
    if (ActorInfo->IsNetAuthority())
    {
        if (!Attacker->GetAttackDamage(AttackId, CurrentAttackDamage) || !FMath::IsFinite(CurrentAttackDamage) || CurrentAttackDamage <= 0.0f)
        {
            EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
            return;
        }
    }

    // 기존 Action의 비용·쿨다운 적용 및 선택적 몽타주 재생
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

bool UTBGameplayAbility_Attack::CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
    return Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
}

void UTBGameplayAbility_Attack::OnActionCommitted()
{
    Super::OnActionCommitted();

    if (!CurrentActorInfo || !CurrentActorInfo->IsNetAuthority())
    {
        return;
    }

    ATBCharacterBase* Attacker = Cast<ATBCharacterBase>(GetAvatarActorFromActorInfo());

    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();

    if (!IsValid(Attacker) || !IsValid(ASC))
    {
        return;
    }

    // 공격 시작 시 강화 여부와 피해량 확정
    bCurrentAttackEnhanced = Attacker->ConsumeAttackEnhancement(AttackId, CurrentAttackDamage);

    if (ShouldExecuteAttackVisualOnCommit() && AttackVisualCueTag.IsValid())
    {
        FGameplayCueParameters Parameters;
        Parameters.Instigator = Attacker;
        Parameters.EffectCauser = Attacker;

        // 강화 상태가 바뀌어도 이번 공격의 연출 선택 정보 유지
        Parameters.NormalizedMagnitude = bCurrentAttackEnhanced ? 1.0f : 0.0f;

        FScopedPredictionWindow CuePredictionWindow(ASC, FPredictionKey(), false);

        if (ShouldKeepAttackVisualUntilAbilityEnd())
        {
            // GAS가 이번 어빌리티에 등록한 Cue를 정상 종료·취소 시 제거
            K2_AddGameplayCueWithParams(AttackVisualCueTag, Parameters, true);

            // OnActive 처리 중 취소되어 등록보다 종료가 먼저 완료된 경우 정리
            if (!IsActive())
            {
                K2_RemoveGameplayCue(AttackVisualCueTag);
            }
        }
        else
        {
            ASC->ExecuteGameplayCue(AttackVisualCueTag, Parameters);
        }
    }
}

bool UTBGameplayAbility_Attack::IsAllowedAttackHit(const FHitResult& HitResult) const
{
    if (!IsActive())
    {
        return false;
    }

    return IsAllowedDamageHit(Cast<ATBCharacterBase>(GetAvatarActorFromActorInfo()), GetAbilitySystemComponentFromActorInfo(), HitResult, CurrentAttackDamage, AllowedTargetClasses, RequiresUnblockedAttackerOnHit());
}

const FGameplayTagContainer* UTBGameplayAbility_Attack::GetCooldownTags() const
{
    if (!bUsePlayerPrimaryAttackCooldown)
    {
        return Super::GetCooldownTags();
    }

    static const FGameplayTagContainer CooldownTags(TBGameplayTags::Cooldown_PrimaryAttack);

    return &CooldownTags;
}

void UTBGameplayAbility_Attack::ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
    if (!bUsePlayerPrimaryAttackCooldown)
    {
        Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
        return;
    }

    const ATBPlayerState* PS = ActorInfo ? Cast<ATBPlayerState>(ActorInfo->OwnerActor.Get()) : nullptr;

    if (!IsValid(PS))
    {
        return;
    }

    const float Interval = PS->GetPrimaryAttackInterval();

    const TSubclassOf<UGameplayEffect> EffectClass = PS->GetPrimaryAttackCooldownEffectClass();

    if (!EffectClass || !FMath::IsFinite(Interval) || Interval <= 0.0f)
    {
        return;
    }

    FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Handle, ActorInfo, ActivationInfo, EffectClass, GetAbilityLevel(Handle, ActorInfo));

    if (!Spec.IsValid())
    {
        return;
    }

    Spec.Data->SetDuration(Interval, true);

    ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
}
