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

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 상태가 유지되는 동안 재생할 Niagara
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UNiagaraSystem> LoopSystem;

	// Custom Primitive Data 0번을 사용하는 머티리얼의 종료 페이드 시간
	// 0이면 즉시 정리, 입자 수명과 무관하게 지정 시간 안에 종료
	UPROPERTY(EditDefaultsOnly, Category = "Effects", meta = (ClampMin = "0.0", Units = "s"))
	float EffectFadeOutDuration = 0.0f;

	// 대상 메시의 부착 소켓과 소켓 기준 보정값
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FName SocketName = NAME_None;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector EffectScale = FVector::OneVector;

	// 상태 유지 중 반복 재생할 소리, 미지정 시 소리 없음
	// 반복 여부는 사운드 에셋의 Looping 설정 사용
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> LoopSound;

private:
	// 현재 큐 인스턴스가 생성한 이펙트
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveEffect;

	// 현재 큐 인스턴스가 재생 중인 루프 사운드
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveSound;

	float EffectFadeElapsed = 0.0f;
	bool bFadingOut = false;

	void StopLoopEffect();

	// 이펙트와 같은 위치의 루프 사운드 부착·정지
	void StartLoopSound(USceneComponent* AttachTo);
	void StopLoopSound();
};
