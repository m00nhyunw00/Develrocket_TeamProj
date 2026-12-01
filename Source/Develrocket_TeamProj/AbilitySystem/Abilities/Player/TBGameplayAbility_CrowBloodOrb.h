#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_ChargedProjectile.h"
#include "TBGameplayAbility_CrowBloodOrb.generated.h"

// 크로우 전용 혈액 구체의 크기·피해량·스턴 확장
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_CrowBloodOrb : public UTBGameplayAbility_ChargedProjectile
{
    GENERATED_BODY()

public:
    UTBGameplayAbility_CrowBloodOrb();

protected:
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.1", Units = "cm"))
    float MinimumOrbDiameter = 12.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.1", Units = "cm"))
    float MaximumOrbDiameter = 36.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.01"))
    float MinimumDamageMultiplier = 1.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.01"))
    float MaximumDamageMultiplier = 2.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.0", Units = "s"))
    float MinimumStunSeconds = 0.2f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb", meta = (ClampMin = "0.0", Units = "s"))
    float MaximumStunSeconds = 1.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Orb")
    TSubclassOf<UGameplayEffect> StunEffectClass;

    virtual bool ValidateChargeConfiguration() const override;
    virtual bool InitializeChargePreview(ATBProjectile* Preview, float StartServerTime) const override;
    virtual bool InitializeReleasedChargePreview(ATBProjectile* Preview) const override;
    virtual bool GetProjectileLaunchTransform_Implementation(FTransform& OutTransform) const override;
    virtual bool ConfigureProjectileBeforeLaunch(ATBProjectile* Projectile) override;
    virtual float GetProjectileDamageAtLaunch() const override;
};
