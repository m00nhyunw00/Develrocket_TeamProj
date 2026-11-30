#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Reload.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"
#include "Character/Player/TBPlayer.h"
#include "Components/TBStealthComponent.h"
#include "GameplayEffect.h"
#include "TBGameplayTags.h"

UTBGameplayAbility_Reload::UTBGameplayAbility_Reload()
{
    SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat_Reload));

    // 소유 클라이언트에서 몽타주 예측 재생
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

    // 재장전 완료 시 서버에서 비용 적용
    bCommitOnActivate = false;

    // 재장전의 상태 및 실행 제한
    ActivationOwnedTags.AddTag(TBGameplayTags::State_Combat);
    ActivationOwnedTags.AddTag(TBGameplayTags::State_Reloading);
    CancelAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Aim);

    ActivationBlockedTags.AddTag(TBGameplayTags::State_Combat);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Dead);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Stunned);
    ActivationBlockedTags.AddTag(TBGameplayTags::State_Draining);
}

void UTBGameplayAbility_Reload::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    // 완료 시 비용을 확정하므로 재장전 시작 성공을 별도로 전달
    if (IsActive())
    {
        if (ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo()))
        {
            if (UTBStealthComponent* Stealth = Player->GetStealthComponent()) Stealth->NotifyActionStarted(this);
        }
    }
}

int32 UTBGameplayAbility_Reload::GetReloadableRounds(const UTBPlayerAttributeSet& Attributes, bool bIgnoreBloodCost) const
{
    if (BloodCostPerRound < 1)
    {
        return 0;
    }

    const int32 MissingRounds = FMath::FloorToInt(Attributes.GetMaxLoadedBlood() - Attributes.GetLoadedBlood());

    // 로비: 혈액 보유량과 무관하게 빈 탄창만큼 장전
    if (bIgnoreBloodCost)
    {
        return FMath::Max(0, MissingRounds);
    }

    const int32 AffordableRounds = FMath::FloorToInt(Attributes.GetBlood() / BloodCostPerRound);
    return FMath::Max(0, FMath::Min(MissingRounds, AffordableRounds));
}

bool UTBGameplayAbility_Reload::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
    const UAbilitySystemComponent* ASC =
        ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;

    const UTBPlayerAttributeSet* Attributes =
        IsValid(ASC) ? ASC->GetSet<UTBPlayerAttributeSet>() : nullptr;

    // State.Lobby는 GameMode가 TagOnly로 복제하므로 예측 실행하는 클라와 서버의 판정이 같음
    const bool bLobby = IsValid(ASC) && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby);
    return Attributes && GetCostGameplayEffect() && GetReloadableRounds(*Attributes, bLobby) > 0;
}

void UTBGameplayAbility_Reload::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
    // 재장전 자원 변경은 서버에서만 확정
    if (!ActorInfo || !ActorInfo->IsNetAuthority())
    {
        return;
    }

    UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

    const UTBPlayerAttributeSet* Attributes =
        IsValid(ASC) ? ASC->GetSet<UTBPlayerAttributeSet>() : nullptr;

    const UGameplayEffect* ReloadEffect = GetCostGameplayEffect();

    if (!Attributes || !ReloadEffect)
    {
        return;
    }

    // 재장전 완료 시점의 혈액과 탄창 여유로 다시 계산 (로비면 혈액 무시)
    const bool bLobby = ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby);
    const int32 ReloadAmount = GetReloadableRounds(*Attributes, bLobby);
    if (ReloadAmount <= 0)
    {
        return;
    }

    // 이번 재장전에 사용할 GE Spec 생성
    FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(ReloadEffect->GetClass(), GetAbilityLevel(Handle, ActorInfo), MakeEffectContext(Handle, ActorInfo));

    if (!Spec.IsValid())
    {
        return;
    }

    // 보유 혈액 소모 및 탄창 충전량 전달
    // 로비면 혈액 소모 0, 탄창 충전만 적용
    const float BloodCost = bLobby ? 0.0f : static_cast<float>(ReloadAmount) * BloodCostPerRound;
    Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Reload_BloodCost, -BloodCost);
    Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Reload_LoadedGain, ReloadAmount);

    const FActiveGameplayEffectHandle AppliedHandle =
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

    // 재장전 적용 성공 시 실제 장전량 저장
    if (AppliedHandle.WasSuccessfullyApplied())
    {
        ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetAmmoAtLastReloadAttribute(), Attributes->GetLoadedBlood());
    }
}

void UTBGameplayAbility_Reload::HandleActionMontageCompleted()
{
    // 클라이언트는 서버의 재장전 확정 및 종료를 대기
    if (!CurrentActorInfo || !CurrentActorInfo->IsNetAuthority())
    {
        return;
    }

    // 완료 시 비용 및 충전 상태 재검사
    if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }

    // 공통 정상 종료 처리
    Super::HandleActionMontageCompleted();
}
