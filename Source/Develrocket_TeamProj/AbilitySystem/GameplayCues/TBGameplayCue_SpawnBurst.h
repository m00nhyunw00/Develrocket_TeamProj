#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Static.h"
#include "TBGameplayCue_SpawnBurst.generated.h"

class UNiagaraSystem;
class USoundBase;

// 매치 시작·부활 순간 캐릭터에 Niagara를 한 번만 재생 (GameplayCue.Player.Spawn)
// - 루프형 이펙트(예: 준비 NPC의 NS_Cursed_Magic_Buff1_Loop)도 PlayDuration 뒤 새 입자 생성을 멈춰 한 번으로 끝냄
// - 남은 입자는 자연스럽게 사라지고 컴포넌트는 자동 삭제
// - 에셋 탐색을 위해 BP 자식(GC_Player_Spawn)을 만들어 Niagara를 지정해서 사용
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_SpawnBurst : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	UTBGameplayCue_SpawnBurst();

	// 순간 연출이라 Executed 이벤트만 처리
	virtual bool HandlesEvent(EGameplayCueEvent::Type EventType) const override;

	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	TObjectPtr<UNiagaraSystem> SpawnSystem;

	// 새 입자를 만드는 시간. 이후 Deactivate로 생성만 멈춤 (루프 이펙트를 한 번으로 끝내는 값)
	UPROPERTY(EditDefaultsOnly, Category = "Effects", meta = (ClampMin = "0.01", Units = "s"))
	float PlayDuration = 1.5f;

	// 메시 소켓과 보정값 (소켓을 비우면 메시 원점)
	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FName SocketName = NAME_None;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, Category = "Effects")
	FVector EffectScale = FVector::OneVector;

	// 등장 순간 캐릭터 위치에서 한 번 재생
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> SpawnSound;
};
