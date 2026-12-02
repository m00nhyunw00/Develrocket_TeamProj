#include "AbilitySystem/Abilities/TBGameplayAbility_DashAttack.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionMoveToForce.h"
#include "AbilitySystemComponent.h"
#include "Character/Player/TBAmanai.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "GameplayEffect.h"
#include "TBGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"

UTBGameplayAbility_DashAttack::UTBGameplayAbility_DashAttack()
{
    SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat_Mobility));
    AttackId = TBGameplayTags::Ability_Combat_Mobility;
    AttackVisualCueTag = TBGameplayTags::GameplayCue_Amanai_Attack_Dash;

    // 질풍참 실행 중 일반 이동·점프 입력 차단
    ActivationOwnedTags.AddTag(TBGameplayTags::State_MovementBlocked);
}

void UTBGameplayAbility_DashAttack::ActivateAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    // 부모의 CommitAbility에서 새 쿨타임을 적용하기 전에 추적 정보 초기화
    DashCooldownHandle.Invalidate();
    bCooldownResetThisActivation = false;
    PendingDashDirection = FVector::ZeroVector;
    ReleaseDashLookInput();
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UTBGameplayAbility_DashAttack::ApplyCooldown(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo) const
{
    if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
    {
        return;
    }

    // 클라이언트 예측 및 초기화 기능을 사용하지 않는 경우 기존 처리
    if (!ActorInfo->IsNetAuthority() || !bResetCooldownOnKill || bUsePlayerPrimaryAttackCooldown)
    {
        Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
        return;
    }

    UGameplayEffect* CooldownGE = GetCooldownGameplayEffect();
    if (!CooldownGE)
    {
        return;
    }

    // 이번 질풍참의 쿨타임 효과를 한 번 적용하고 핸들 저장
    DashCooldownHandle = ApplyGameplayEffectToOwner(Handle, ActorInfo, ActivationInfo,
        CooldownGE, GetAbilityLevel(Handle, ActorInfo));
}

void UTBGameplayAbility_DashAttack::OnMeleeTargetKilled(AActor* KilledTarget)
{
    if (!bResetCooldownOnKill || bCooldownResetThisActivation || !IsActive()
        || !IsValid(KilledTarget) || !CurrentActorInfo || !CurrentActorInfo->IsNetAuthority())
    {
        return;
    }

    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    AActor* Avatar = GetAvatarActorFromActorInfo();
    if (!IsValid(ASC) || !IsValid(Avatar) || ASC->GetAvatarActor() != Avatar
        || !DashCooldownHandle.IsValid() || !ASC->GetActiveGameplayEffect(DashCooldownHandle))
    {
        return;
    }

    // 효과 제거 콜백 재진입 시 중복 초기화 방지
    const FActiveGameplayEffectHandle HandleToRemove = DashCooldownHandle;
    DashCooldownHandle.Invalidate();
    bCooldownResetThisActivation = true;

    if (ASC->RemoveActiveGameplayEffect(HandleToRemove))
    {
        if (AActor* ASCOwner = ASC->GetOwner())
        {
            ASCOwner->ForceNetUpdate();
        }
    }
}

void UTBGameplayAbility_DashAttack::OnActionCommitted()
{
    Super::OnActionCommitted();

    ATBAmanai* Character = Cast<ATBAmanai>(GetAvatarActorFromActorInfo());
    if (!IsActive() || !IsValid(Character))
    {
        return;
    }

    const FRotator DashViewRotation = Character->GetBaseAimRotation();
    if (DashViewRotation.ContainsNaN())
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }

    PendingDashDirection = DashViewRotation.Vector().GetSafeNormal();

    // 예측 실행에서도 준비 동작부터 돌진 종료까지 시전 시선 유지
    APlayerController* Controller = Cast<APlayerController>(Character->GetController());
    if (IsValid(Controller) && Controller->IsLocalController())
    {
        if (!bOwnsDashLookInputLock)
        {
            DashLookController = Controller;
            bOwnsDashLookInputLock = true;
            Controller->SetIgnoreLookInput(true);
        }

        // 같은 프레임에 먼저 누적된 마우스 입력까지 제거
        Controller->RotationInput = FRotator::ZeroRotator;
        Controller->SetControlRotation(DashViewRotation);
    }
}

void UTBGameplayAbility_DashAttack::StartDashFromMeleeTrace(ATBAmanai& Character)
{
    if (!IsActive() || GetAvatarActorFromActorInfo() != &Character || PendingDashDirection.IsNearlyZero())
    {
        return;
    }

    // 이번 발동에서 저장한 시선 방향을 한 번만 사용
    const FVector Direction = PendingDashDirection;
    PendingDashDirection = FVector::ZeroVector;

    UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
    if (!Movement || Movement->MovementMode == MOVE_None
        || !FMath::IsFinite(DashDistance) || DashDistance <= 0.0f
        || !FMath::IsFinite(DashDuration) || DashDuration <= 0.0f)
    {
        FinishDashTravel();
        return;
    }

    const float DashSpeed = DashDistance / DashDuration;
    if (!FMath::IsFinite(DashSpeed))
    {
        FinishDashTravel();
        return;
    }

    if (AController* Controller = Character.GetController())
    {
        Controller->SetControlRotation(Direction.Rotation());
    }

    DashingCharacter = &Character;
    Character.SetDashPawnPassThrough(true);
    Movement->SetMovementMode(MOVE_Flying);

    // 충돌 여부와 관계없이 같은 시간 동안 입력 시선 방향의 속도를 적용
    UAbilityTask_ApplyRootMotionConstantForce* Task =
        UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
            this, TEXT("AmanaiDash"), Direction, DashSpeed, DashDuration,
            false, nullptr, ERootMotionFinishVelocityMode::SetVelocity,
            FVector::ZeroVector, 0.0f, false);

    if (!Task)
    {
        FinishDashTravel();
        return;
    }

    Task->OnFinish.AddDynamic(this, &ThisClass::FinishDashTravel);

    // 서버에서 확정된 돌진 시작·지속 시간을 모든 클라이언트에 전달
    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    if (CurrentActorInfo && CurrentActorInfo->IsNetAuthority() && IsValid(ASC) && AttackVisualCueTag.IsValid())
    {
        FGameplayCueParameters Parameters;
        Parameters.Instigator = &Character;
        Parameters.EffectCauser = &Character;
        Parameters.RawMagnitude = DashDuration;

        DashVisualASC = ASC;
        ActiveDashVisualCueTag = AttackVisualCueTag;

        FScopedPredictionWindow CuePredictionWindow(ASC, FPredictionKey(), false);
        ASC->AddGameplayCue(ActiveDashVisualCueTag, Parameters);
    }

    // Cue 처리 중 취소된 실행의 이동 태스크 활성화 방지
    if (!IsActive())
    {
        return;
    }

    Task->ReadyForActivation();
}

void UTBGameplayAbility_DashAttack::StopDashVisual()
{
    UAbilitySystemComponent* ASC = DashVisualASC.Get();
    const FGameplayTag CueTag = ActiveDashVisualCueTag;

    // Remove 콜백 재진입과 정상 종료 이후의 중복 정리 방지
    DashVisualASC.Reset();
    ActiveDashVisualCueTag = FGameplayTag();

    if (IsValid(ASC) && CueTag.IsValid())
    {
        FScopedPredictionWindow CuePredictionWindow(ASC, FPredictionKey(), false);
        ASC->RemoveGameplayCue(CueTag);
    }
}

void UTBGameplayAbility_DashAttack::FinishDashTravel()
{
    // 후속 몽타주 종료를 기다리지 않고 실제 돌진 종료 시 시선 입력 복구
    ReleaseDashLookInput();

    // 캐릭터가 이미 소멸한 경우에도 남아 있는 돌진 Cue 제거
    StopDashVisual();

    ATBAmanai* Character = DashingCharacter.Get();
    DashingCharacter.Reset();

    if (!Character)
    {
        return;
    }

    if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
    {
        // 사망 등으로 이미 다른 이동 모드가 적용된 경우 해당 상태 보존
        if (Movement->MovementMode == MOVE_Flying)
        {
            Movement->SetMovementMode(MOVE_Falling);
        }
    }

    Character->SetDashPawnPassThrough(false);
}

void UTBGameplayAbility_DashAttack::ReleaseDashLookInput()
{
    APlayerController* Controller = DashLookController.Get();
    const bool bHadLookInputLock = bOwnsDashLookInputLock;

    // 취소·완료 콜백의 중복 호출과 컨트롤러 교체에 대한 해제 소유권 정리
    DashLookController.Reset();
    bOwnsDashLookInputLock = false;

    if (bHadLookInputLock && IsValid(Controller))
    {
        Controller->SetIgnoreLookInput(false);
    }
}

void UTBGameplayAbility_DashAttack::EndAbility(FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility, bool bWasCancelled)
{
    // 정상 종료·취소는 남은 쿨타임을 유지하고 추적 정보만 정리
    DashCooldownHandle.Invalidate();
    PendingDashDirection = FVector::ZeroVector;
    FinishDashTravel();

    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
