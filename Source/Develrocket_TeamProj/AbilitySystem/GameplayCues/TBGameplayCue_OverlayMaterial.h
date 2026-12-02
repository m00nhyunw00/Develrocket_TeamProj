#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Actor.h"
#include "TBGameplayCue_OverlayMaterial.generated.h"

class UMaterialInterface;
class UMeshComponent;

// 상태가 유지되는 동안 대상의 메시 전체에 오버레이 머티리얼을 덧입힘
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API ATBGameplayCue_OverlayMaterial : public AGameplayCueNotify_Actor
{
	GENERATED_BODY()

public:
	ATBGameplayCue_OverlayMaterial(const FObjectInitializer& ObjectInitializer);

	virtual bool WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;

	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;

	virtual bool Recycle() override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 기존 머티리얼 위에 한 겹 더 그릴 코팅 머티리얼
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UMaterialInterface> OverlayMaterial;

private:
	// 코팅한 메시와 코팅 전 오버레이, 같은 인덱스끼리 짝
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UMeshComponent>> CoatedMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> PreviousOverlays;

	void RestoreOverlays();
};
