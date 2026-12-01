#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TBStealthComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UTBGameplayAbility_Roll;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneComponent;

USTRUCT()
struct FTBStealthVisualState
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> Component;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DynamicMaterials;

	bool bWasVisible = true;
	bool bCastShadow = false;
	bool bRenderCustomDepth = false;
	bool bFirstPersonVisual = false;
	uint8 AnimTickOption = 0;
};

// 서버의 은신 수명과 각 화면의 표시 보간 관리. 충돌과 피해 판정은 유지한다.
UCLASS(ClassGroup = (Character), meta = (BlueprintSpawnableComponent))
class DEVELROCKET_TEAMPROJ_API UTBStealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTBStealthComponent();
	void InitializeAbilitySystem(UAbilitySystemComponent* InASC);
	void UninitializeAbilitySystem();
	// 비용 확정 이후 별도 시작 조건이 있는 액션에서 성공 시 호출
	void NotifyActionStarted(UGameplayAbility* Ability);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Stealth")
	void StartStealth();
	// 시작이 확정된 현재 구르기만 행동 검사에서 제외하는 서버 진입
	void StartStealthForRoll(const UTBGameplayAbility_Roll* Roll);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Stealth")
	void BreakStealth();
	UFUNCTION(BlueprintPure, Category = "Stealth")
	bool IsStealthed() const { return bStealthActive; }
	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetStealthVisibility() const { return StealthVisibility; }
	UFUNCTION(BlueprintPure, Category = "Stealth")
	float GetFirstPersonVisibility() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 은신 시작부터 해제까지의 시간. 해제 이후 복귀 페이드는 별도로 진행한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stealth", meta = (ClampMin = "0.01", Units = "s"))
	float StealthDuration = 2.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stealth", meta = (ClampMin = "0.01", Units = "s"))
	float FadeDuration = 0.15f;
	// 자신의 팔·총은 완전히 숨기지 않고 이 표시 비율까지만 흐리게 처리
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stealth", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FirstPersonStealthVisibility = 0.3f;

private:
	UPROPERTY(ReplicatedUsing = OnRep_StealthActive)
	bool bStealthActive = false;
	UFUNCTION()
	void OnRep_StealthActive();

	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle AbilityCommittedHandle;
	FDelegateHandle DeadTagHandle;
	FDelegateHandle StunnedTagHandle;
	FTimerHandle StealthTimer;
	bool bOwnsStealthTag = false;
	float StealthVisibility = 1.0f;
	float FadeStartVisibility = 1.0f;
	float FadeTargetVisibility = 1.0f;
	float FadeElapsed = 0.0f;

	UPROPERTY(Transient)
	TArray<FTBStealthVisualState> VisualStates;

	void HandleAbilityCommitted(UGameplayAbility* Ability);
	void HandleBlockingTagChanged(const FGameplayTag Tag, int32 NewCount);
	bool HasBlockingAction(const UTBGameplayAbility_Roll* AllowedRoll) const;
	void StartStealthInternal(const UTBGameplayAbility_Roll* AllowedRoll);
	void BeginFade();
	void CaptureVisuals();
	void ApplyVisibility();
	void RestoreVisuals();
};
