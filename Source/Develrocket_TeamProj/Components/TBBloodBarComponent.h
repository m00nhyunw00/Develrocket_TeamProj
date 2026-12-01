#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "TBBloodBarComponent.generated.h"

class UAbilitySystemComponent;
struct FOnAttributeChangeData;
struct FGameplayTag;

// World-space blood bar bound to the owner's GAS attributes.
UCLASS(ClassGroup=(UI), meta=(BlueprintSpawnableComponent))
class DEVELROCKET_TEAMPROJ_API UTBBloodBarComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	UTBBloodBarComponent();
	void BindAbilitySystem(UAbilitySystemComponent* InASC);
	void UnbindAbilitySystem();
	void RecordAttackedTarget(AActor* Target);
	void ClearAttackedTarget();
	void SetOwnerDead(bool bDead);
	void ClearSelectionsForOwner();
	AActor* GetLastAttackedTarget() const { return LastAttackedTarget; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Interval between local camera line-of-sight checks.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blood Bar|Visibility", meta=(ClampMin="0.05", Units="s"))
	float VisibilityCheckInterval = 0.1f;

private:
	UPROPERTY(ReplicatedUsing=OnRep_LastAttackedTarget)
	TObjectPtr<AActor> LastAttackedTarget;
	UFUNCTION()
	void OnRep_LastAttackedTarget();
	void SetLocallySelected(bool bSelected);
	void HandleBloodChanged(const FOnAttributeChangeData& Data);
	void HandleVisibilityTagChanged(FGameplayTag Tag, int32 NewCount);
	void RefreshBloodBar();
	void UpdateBarVisibility();
	FTimerHandle VisibilityTimer;
	TWeakObjectPtr<UTBBloodBarComponent> PreviouslySelectedBar;
	bool bLocallySelected = false;
	bool bOwnerDead = false;
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle BloodChangedHandle;
	FDelegateHandle MaxBloodChangedHandle;
	FDelegateHandle DeadTagChangedHandle;
	FDelegateHandle StealthTagChangedHandle;
};
