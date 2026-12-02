#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Attack.h"
#include "Combat/TBHeadshotSettings.h"
#include "TBGameplayAbility_Projectile.generated.h"

class ATBProjectile;

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Projectile : public UTBGameplayAbility_Attack
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Projectile();

	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	virtual bool CompletesAttackActionDuringActivation() const override
	{
		return true;
	}

protected:
	// 발사할 투사체에 복사할 헤드샷 허용 여부와 피해 배율
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Headshot")
	FTBHeadshotSettings HeadshotSettings;

	// 일반 투사체의 즉시 발사와 차징 투사체의 지연 발사 구분
	virtual bool ShouldLaunchProjectileOnActivate() const { return true; }
	// 서버 생성·피해량 전달·발사·소유권 분리의 공통 처리
	bool LaunchAttackProjectile();
	// 발사 전에 적용할 스킬별 투사체 설정
	virtual bool ConfigureProjectileBeforeLaunch(ATBProjectile* Projectile) { return true; }
	virtual float GetProjectileDamageAtLaunch() const { return CurrentAttackDamage; }

	// 이번 기능에서 발사할 투사체 BP
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Projectile")
	TSubclassOf<ATBProjectile> ProjectileClass;

	// 눈 위치에서 목표 지점을 찾는 조준 검사 거리
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Projectile", meta = (ClampMin = "1.0", Units = "cm"))
	float ProjectileAimTraceDistance = 10000.0f;

	// 눈 위치를 기준으로 한 발사 높이 보정값
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Projectile", meta = (Units = "cm"))
	float ProjectileSpawnHeightOffset = 0.0f;

	// 스킬별 발사 위치·방향 확장 지점
	UFUNCTION(BlueprintNativeEvent, Category = "Combat|Projectile")
	bool GetProjectileLaunchTransform(FTransform& OutTransform) const;

	virtual bool GetProjectileLaunchTransform_Implementation(FTransform& OutTransform) const;
	// 발사 원점과 별개로 카메라 조준선의 목표 지점 계산
	bool GetProjectileAimPoint(FVector& OutAimPoint) const;

	// 발사 후 행동 제한이 생겨도 비행 중 명중 허용
	virtual bool RequiresUnblockedAttackerOnHit() const override
	{
		return false;
	}

	// 발사 후 몽타주 완료까지 행동 유지 여부
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Recovery")
	bool bWaitForRecovery = false;

	virtual bool ShouldWaitForMontageEnd() const override
	{
		return bWaitForRecovery;
	}

private:
	// 발사 준비 중인 투사체 관리
	TWeakObjectPtr<ATBProjectile> ActiveProjectile;
};
