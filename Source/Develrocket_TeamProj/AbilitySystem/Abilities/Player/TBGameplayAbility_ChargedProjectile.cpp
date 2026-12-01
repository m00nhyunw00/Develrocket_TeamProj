#include "AbilitySystem/Abilities/Player/TBGameplayAbility_ChargedProjectile.h"

#include "Abilities/Tasks/AbilityTask_WaitGameplayTag.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayEffect.h"
#include "Projectiles/TBProjectile.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"

UTBGameplayAbility_ChargedProjectile::UTBGameplayAbility_ChargedProjectile()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
    bRetriggerInstancedAbility = false;
    bCommitOnActivate = true;
    bWaitForRecovery = true;

    // 이동·시점은 유지하고 전투 입력과 흡혈 전환 제한
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_PrimaryAttack);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_SecondaryAction);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Aim);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Melee);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Reload);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Mobility);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Skill1);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Skill2);
    BlockAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Interaction);

    // 차징 전에 켜져 있던 정밀 조준 해제
    CancelAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_SecondaryAction);
    CancelAbilitiesWithTag.AddTag(TBGameplayTags::Ability_Combat_Aim);
}

bool UTBGameplayAbility_ChargedProjectile::ValidateChargeConfiguration() const
{
    const UGameplayEffect* CooldownEffect = GetCooldownGameplayEffect();
    return FMath::IsFinite(FullChargeSeconds) && FullChargeSeconds > 0.0f
        && FMath::IsFinite(MaximumHoldSeconds) && MaximumHoldSeconds >= FullChargeSeconds
        && FMath::IsFinite(FiredCooldownSeconds) && FiredCooldownSeconds > 0.0f
        && !ChargePreviewLocationOffset.ContainsNaN() && !bUsePlayerPrimaryAttackCooldown
        && (!bWaitForLaunchNotify || ThirdPersonMontage)
        && CooldownEffect && CooldownEffect->DurationPolicy == EGameplayEffectDurationType::HasDuration
        && GetCooldownTags() && !GetCooldownTags()->IsEmpty();
}

void UTBGameplayAbility_ChargedProjectile::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    bCharging = false;
    bAwaitingLaunch = false;
    bFired = false;
    bEndingCharge = false;
    bFiredCooldownApplied = false;
    ReleasedChargeAlpha = 0.0f;

    ATBPlayer* Player = ActorInfo ? Cast<ATBPlayer>(ActorInfo->AvatarActor.Get()) : nullptr;
    if (!IsValid(Player) || !GetWorld() || !ValidateChargeConfiguration())
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 시작 비용은 부모 Commit 한 번, 쿨다운은 발사까지 유예
    SetCanBeCanceled(false);
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    if (!IsActive()) return;
    if (Player->IsActionBlocked())
    {
        OnChargeInterrupted();
        return;
    }

    ChargeStartTime = GetWorld()->GetTimeSeconds();
    bCharging = true;
    StartChargePresentation();
    if (!IsActive()) return;

    // 사용자 입력 취소와 구분되는 강제 상태 중단
    const FGameplayTag InterruptTags[] = { TBGameplayTags::State_Dead, TBGameplayTags::State_Stunned, TBGameplayTags::State_Draining };
    for (const FGameplayTag& Tag : InterruptTags)
    {
        if (!IsActive()) return;
        UAbilityTask_WaitGameplayTagAdded* Task = UAbilityTask_WaitGameplayTagAdded::WaitGameplayTagAdd(this, Tag, nullptr, true);
        if (!Task)
        {
            OnChargeInterrupted();
            return;
        }
        Task->Added.AddDynamic(this, &ThisClass::OnChargeInterrupted);
        Task->ReadyForActivation();
    }
    if (!IsActive()) return;

    // 서버의 자동 발사와 소유 클라이언트의 연출 예측
    GetWorld()->GetTimerManager().SetTimer(MaximumHoldTimer, this, &ThisClass::OnMaximumHoldReached, MaximumHoldSeconds, false);
    ReleaseTask = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);
    if (!ReleaseTask)
    {
        OnChargeInterrupted();
        return;
    }
    ReleaseTask->OnRelease.AddDynamic(this, &ThisClass::OnInputReleased);
    ReleaseTask->ReadyForActivation();
}

float UTBGameplayAbility_ChargedProjectile::GetChargeAlpha() const
{
    if (!bCharging || !GetWorld() || FullChargeSeconds <= 0.0f) return ReleasedChargeAlpha;
    const double Elapsed = FMath::Max(0.0, GetWorld()->GetTimeSeconds() - ChargeStartTime);
    return FMath::Clamp(static_cast<float>(Elapsed / FullChargeSeconds), 0.0f, 1.0f);
}

void UTBGameplayAbility_ChargedProjectile::OnInputReleased(float TimeHeld)
{
    // 태스크의 해제 이벤트만 사용하고 위력은 각 실행 주체의 경과 시간으로 산정
    if (!FMath::IsFinite(TimeHeld) || TimeHeld < 0.0f) return;
    FireChargedProjectile();
}

void UTBGameplayAbility_ChargedProjectile::OnMaximumHoldReached()
{
    FireChargedProjectile();
}

void UTBGameplayAbility_ChargedProjectile::FireChargedProjectile()
{
    // 해제 패킷과 최대 유지 타이머의 중복 발사 차단
    if (!IsActive() || !bCharging || bFired || bEndingCharge || !CurrentActorInfo) return;
    ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
    if (!IsValid(Player) || Player->IsActionBlocked())
    {
        OnChargeInterrupted();
        return;
    }

    ReleasedChargeAlpha = GetChargeAlpha();
    bCharging = false;
    GetWorld()->GetTimerManager().ClearTimer(MaximumHoldTimer);

    if (bWaitForLaunchNotify)
    {
        bAwaitingLaunch = true;
        // 해제한 순간의 위력을 유지한 채 손을 따라 발사 동작까지 표시
        const TWeakObjectPtr<ATBProjectile> Previews[] = { ServerChargePreview, LocalChargePreview };
        for (const TWeakObjectPtr<ATBProjectile>& Preview : Previews)
        {
            if (Preview.IsValid() && !InitializeReleasedChargePreview(Preview.Get()))
            {
                OnChargeInterrupted();
                return;
            }
        }
        StopChargeMontages();
        if (IsActive()) PlayActionMontages(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);
        return;
    }

    StopChargePresentation();
    if (!IsActive() || !LaunchReleasedProjectile()) return;

    // 즉시 발사 모드의 기존 후딜 재생 유지
    PlayActionMontages(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);
    if (IsActive() && !bWaitForRecovery) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTBGameplayAbility_ChargedProjectile::LaunchChargedProjectileFromNotify()
{
    if (!IsActive() || !bAwaitingLaunch || bFired || bEndingCharge || !CurrentActorInfo) return;
    ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
    if (!IsValid(Player) || Player->IsActionBlocked())
    {
        OnChargeInterrupted();
        return;
    }

    bAwaitingLaunch = false;
    DestroyChargePreviews();
    if (!LaunchReleasedProjectile()) return;
    if (IsActive() && !bWaitForRecovery) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

bool UTBGameplayAbility_ChargedProjectile::LaunchReleasedProjectile()
{
    bFired = true;

    if (CurrentActorInfo->IsNetAuthority())
    {
        if (!LaunchAttackProjectile())
        {
            bFired = false;
            if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
            return false;
        }

        // 발사체가 즉시 충돌해도 성공한 발사에는 쿨다운 적용
        ApplyCooldown(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);
    }
    else
    {
        MarkAttackActionCompleted();
    }

    if (!IsActive()) return false;
    SetCanBeCanceled(true);
    return true;
}

void UTBGameplayAbility_ChargedProjectile::ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
    // 활성화 Commit에서는 생략하고 서버 발사 성공 후 한 번만 처리
    if (!bFired || bFiredCooldownApplied || !ActorInfo || !ActorInfo->IsNetAuthority()) return;
    FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Handle, ActorInfo, ActivationInfo, CooldownGameplayEffectClass, GetAbilityLevel(Handle, ActorInfo));
    if (!Spec.IsValid()) return;

    bFiredCooldownApplied = true;
    Spec.Data->SetDuration(FiredCooldownSeconds, true);
    ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
}

bool UTBGameplayAbility_ChargedProjectile::InitializeChargePreview(ATBProjectile* Preview, float StartServerTime) const
{
    // 공통 차징은 외형 크기 변경을 강제하지 않음
    return Preview && Preview->InitializeChargePreview(StartServerTime, FullChargeSeconds, 0.0f, 0.0f);
}

bool UTBGameplayAbility_ChargedProjectile::InitializeReleasedChargePreview(ATBProjectile* Preview) const
{
    // 공통 차징 투사체는 해제 이후에도 원본 외형 크기 유지
    const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
    const float ServerTime = GameState ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : 0.0f;
    return Preview && Preview->InitializeChargePreview(ServerTime, FullChargeSeconds, 0.0f, 0.0f);
}

ATBProjectile* UTBGameplayAbility_ChargedProjectile::SpawnChargePreview(USkeletalMeshComponent* AttachMesh, bool bLocalPreview)
{
    ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
    if (!IsValid(Player) || !IsValid(AttachMesh) || !GetWorld() || !ProjectileClass) return nullptr;

    const FName Socket = AttachMesh->DoesSocketExist(ChargePreviewSocketName) ? ChargePreviewSocketName : NAME_None;
    const FTransform SpawnTransform = AttachMesh->GetSocketTransform(Socket);
    ATBProjectile* Preview = GetWorld()->SpawnActorDeferred<ATBProjectile>(ProjectileClass, SpawnTransform, Player, Player, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!IsValid(Preview)) return nullptr;

    if (bLocalPreview) Preview->SetReplicates(false);
    Preview->FinishSpawning(SpawnTransform);
    if (!IsActive() || !bCharging || !IsValid(Preview))
    {
        if (IsValid(Preview)) Preview->Destroy();
        return nullptr;
    }

    const AGameStateBase* GameState = GetWorld()->GetGameState();
    const double CurrentServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float StartServerTime = static_cast<float>(CurrentServerTime - (GetWorld()->GetTimeSeconds() - ChargeStartTime));
    if (!InitializeChargePreview(Preview, StartServerTime) || !IsActive() || !bCharging)
    {
        Preview->Destroy();
        return nullptr;
    }

    Preview->AttachToComponent(AttachMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
    Preview->AddActorLocalOffset(ChargePreviewLocationOffset);
    if (!IsActive() || !bCharging)
    {
        Preview->Destroy();
        return nullptr;
    }
    return Preview;
}

void UTBGameplayAbility_ChargedProjectile::StartChargePresentation()
{
    ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!IsValid(Player) || !ASC || !CurrentActorInfo) return;

    if (ChargeThirdPersonMontage && ASC->PlayMontage(this, CurrentActivationInfo, ChargeThirdPersonMontage, 1.0f) > 0.0f)
    {
        if (UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance())
        {
            if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(ChargeThirdPersonMontage)) ChargeThirdPersonMontageInstanceID = Instance->GetInstanceID();
        }
    }
    if (!IsActive() || !bCharging) return;

    if (ChargeFirstPersonMontage)
    {
        if (UAnimInstance* AnimInstance = GetFirstPersonAnimInstance())
        {
            if (AnimInstance->Montage_Play(ChargeFirstPersonMontage) > 0.0f)
            {
                if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(ChargeFirstPersonMontage))
                {
                    ChargeFirstPersonAnimInstance = AnimInstance;
                    ChargeFirstPersonMontageInstanceID = Instance->GetInstanceID();
                }
            }
        }
    }
    if (!IsActive() || !bCharging) return;

    // 원격 관전자용 서버 외형과 소유 플레이어의 1인칭 예측 외형 분리
    if (CurrentActorInfo->IsNetAuthority()) ServerChargePreview = SpawnChargePreview(Player->GetMesh(), false);
    if (!IsActive() || !bCharging) return;
    if (CurrentActorInfo->IsLocallyControlled()) LocalChargePreview = SpawnChargePreview(Player->GetFirstPersonMesh(), true);
}

void UTBGameplayAbility_ChargedProjectile::StopChargePresentation()
{
    DestroyChargePreviews();
    StopChargeMontages();
}

void UTBGameplayAbility_ChargedProjectile::DestroyChargePreviews()
{
    const TWeakObjectPtr<ATBProjectile> Previews[] = { ServerChargePreview, LocalChargePreview };
    ServerChargePreview.Reset();
    LocalChargePreview.Reset();
    for (const TWeakObjectPtr<ATBProjectile>& Preview : Previews)
    {
        if (Preview.IsValid() && !Preview->IsActorBeingDestroyed()) Preview->Destroy();
    }
}

void UTBGameplayAbility_ChargedProjectile::StopChargeMontages()
{
    if (UAnimInstance* AnimInstance = ChargeFirstPersonAnimInstance.Get())
    {
        FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(ChargeFirstPersonMontage);
        if (Instance && Instance->GetInstanceID() == ChargeFirstPersonMontageInstanceID) AnimInstance->Montage_Stop(0.1f, ChargeFirstPersonMontage);
    }
    ChargeFirstPersonAnimInstance.Reset();
    ChargeFirstPersonMontageInstanceID = INDEX_NONE;

    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
    if (ASC && AnimInstance && ASC->GetAnimatingAbility() == this)
    {
        FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(ChargeThirdPersonMontage);
        if (Instance && Instance->GetInstanceID() == ChargeThirdPersonMontageInstanceID) ASC->CurrentMontageStop(0.1f);
    }
    ChargeThirdPersonMontageInstanceID = INDEX_NONE;
}

void UTBGameplayAbility_ChargedProjectile::OnChargeInterrupted()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UTBGameplayAbility_ChargedProjectile::HandleActionMontageCompleted()
{
    // 발사 노티파이 누락 시 미발사 상태로 종료하고 남은 연출 정리
    if (bAwaitingLaunch)
    {
        OnChargeInterrupted();
        return;
    }
    Super::HandleActionMontageCompleted();
}

void UTBGameplayAbility_ChargedProjectile::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo) || bEndingCharge) return;
    bEndingCharge = true;
    bCharging = false;
    bAwaitingLaunch = false;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(MaximumHoldTimer);
    if (ReleaseTask)
    {
        ReleaseTask->EndTask();
        ReleaseTask = nullptr;
    }
    StopChargePresentation();
    SetCanBeCanceled(true);
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
    bEndingCharge = false;
}
