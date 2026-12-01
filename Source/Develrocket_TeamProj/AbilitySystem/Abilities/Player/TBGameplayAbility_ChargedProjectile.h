#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Projectile.h"
#include "TimerManager.h"
#include "TBGameplayAbility_ChargedProjectile.generated.h"

class UAbilityTask_WaitInputRelease;
class USkeletalMeshComponent;
// 입력 유지·해제·자동 발사와 후딜을 처리하는 공통 차징 투사체
UCLASS(Abstract, Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_ChargedProjectile : public UTBGameplayAbility_Projectile
{
    GENERATED_BODY()

public:
    UTBGameplayAbility_ChargedProjectile();

    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
    virtual bool CompletesAttackActionDuringActivation() const override { return false; }

    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    float GetChargeAlpha() const;

    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    bool IsCharging() const { return bCharging; }

    UFUNCTION(BlueprintPure, Category = "Combat|Charge")
    bool HasFired() const { return bFired; }

    // 발사 몽타주의 지정 노티파이에서 실제 투사체 생성
    void LaunchChargedProjectileFromNotify();

protected:
    // 최대 위력까지 필요한 입력 유지 시간
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Charge", meta = (ClampMin = "0.01", Units = "s"))
    float FullChargeSeconds = 2.0f;

    // 차징 시작부터 자동 발사까지의 전체 시간
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Charge", meta = (ClampMin = "0.01", Units = "s"))
    float MaximumHoldSeconds = 5.0f;

    // 발사 성공 시점부터 적용할 고정 쿨다운
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Charge", meta = (ClampMin = "0.01", Units = "s"))
    float FiredCooldownSeconds = 7.0f;

    // 차징 연출과 발사 후딜 몽타주의 분리
    UPROPERTY(EditDefaultsOnly, Category = "Animation|Charge")
    TObjectPtr<UAnimMontage> ChargeThirdPersonMontage;

    UPROPERTY(EditDefaultsOnly, Category = "Animation|Charge")
    TObjectPtr<UAnimMontage> ChargeFirstPersonMontage;

    // 입력 해제 후 발사 몽타주의 Launch 노티파이까지 대기
    UPROPERTY(EditDefaultsOnly, Category = "Animation|Charge")
    bool bWaitForLaunchNotify = false;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Charge")
    FName ChargePreviewSocketName = TEXT("hand_r_ability_socket");

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Charge")
    FVector ChargePreviewLocationOffset = FVector::ZeroVector;

    virtual bool ValidateChargeConfiguration() const;
    virtual bool InitializeChargePreview(ATBProjectile* Preview, float StartServerTime) const;
    virtual bool InitializeReleasedChargePreview(ATBProjectile* Preview) const;
    virtual bool ShouldLaunchProjectileOnActivate() const override { return false; }
    virtual bool ShouldPlayActionMontagesOnActivate() const override { return false; }
    virtual bool ShouldWaitForMontageEnd() const override { return bAwaitingLaunch || Super::ShouldWaitForMontageEnd(); }
    virtual void HandleActionMontageCompleted() override;
    virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const override;

private:
    UFUNCTION()
    void OnInputReleased(float TimeHeld);

    UFUNCTION()
    void OnChargeInterrupted();

    void OnMaximumHoldReached();
    void FireChargedProjectile();
    bool LaunchReleasedProjectile();
    void StartChargePresentation();
    void StopChargePresentation();
    void StopChargeMontages();
    void DestroyChargePreviews();
    ATBProjectile* SpawnChargePreview(USkeletalMeshComponent* AttachMesh, bool bLocalPreview);

    UPROPERTY(Transient)
    TObjectPtr<UAbilityTask_WaitInputRelease> ReleaseTask;

    TWeakObjectPtr<ATBProjectile> ServerChargePreview;
    TWeakObjectPtr<ATBProjectile> LocalChargePreview;
    TWeakObjectPtr<UAnimInstance> ChargeFirstPersonAnimInstance;
    int32 ChargeFirstPersonMontageInstanceID = INDEX_NONE;
    int32 ChargeThirdPersonMontageInstanceID = INDEX_NONE;
    FTimerHandle MaximumHoldTimer;
    double ChargeStartTime = 0.0;
    float ReleasedChargeAlpha = 0.0f;
    bool bCharging = false;
    bool bAwaitingLaunch = false;
    bool bFired = false;
    bool bEndingCharge = false;
    mutable bool bFiredCooldownApplied = false;
};
