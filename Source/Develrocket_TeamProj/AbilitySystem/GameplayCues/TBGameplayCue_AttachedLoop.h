#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Actor.h"
#include "TBGameplayCue_AttachedLoop.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UAudioComponent;
class USoundBase;

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API ATBGameplayCue_AttachedLoop : public AGameplayCueNotify_Actor
{
	GENERATED_BODY()

public:
	ATBGameplayCue_AttachedLoop(const FObjectInitializer& ObjectInitializer);

	virtual bool WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;

	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) override;

	virtual bool Recycle() override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 상태가 유지되는 동안 재생할 Niagara
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UNiagaraSystem> LoopSystem;

	// 대상 메시의 부착 소켓과 소켓 기준 보정값
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FName SocketName = NAME_None;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector EffectScale = FVector::OneVector;

	// 상태가 유지되는 동안 반복 재생할 소리, 미지정 시 소리 없음
	// [이해] 사운드 에셋 쪽에서 Looping이 켜져 있어야 끊기지 않고 반복됨
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> LoopSound;

private:
	// 현재 큐 인스턴스가 생성한 이펙트
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveEffect;

	// 현재 큐 인스턴스가 재생 중인 루프 사운드
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveSound;

	void StopLoopEffect();

	// 이펙트와 같은 위치에 루프 사운드 부착 / 정지
	void StartLoopSound(USceneComponent* AttachTo);
	void StopLoopSound();
};