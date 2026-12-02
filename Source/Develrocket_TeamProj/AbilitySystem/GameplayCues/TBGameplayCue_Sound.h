#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Static.h"
#include "TBGameplayCue_Sound.generated.h"

class USoundBase;

// 소리만 내는 GameplayCue (상태 시작·종료, 순간 이벤트)
// - 태그는 BP 에셋 이름에서 자동 결정 (GC_Player_Stealth → GameplayCue.Player.Stealth)
// - GE의 GameplayCues 목록이나 ASC Add/Remove/ExecuteGameplayCue로 발동, 복제는 GAS가 처리
UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_Sound : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	virtual bool HandlesEvent(EGameplayCueEvent::Type EventType) const override;
	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;
	virtual bool OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;
	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

protected:
	// 순간 이벤트(Execute) 소리, 여러 개면 무작위 선택
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TArray<TObjectPtr<USoundBase>> ExecuteSounds;

	// 상태 시작(Add) 소리
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TArray<TObjectPtr<USoundBase>> ActiveSounds;

	// 상태 종료(Remove) 소리
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TArray<TObjectPtr<USoundBase>> RemoveSounds;

	// 대상을 조종하는 본인 화면에서만 재생 (피격·햇빛처럼 본인 피드백용)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	bool bLocalOwnerOnly = false;

	// 본인 화면에서는 위치 감쇠 없이 2D로 재생
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	bool bPlay2DForLocalOwner = true;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.1"))
	float PitchMin = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.1"))
	float PitchMax = 1.0f;

	// Execute 시 대상 플레이어 캐릭터의 피격 목소리(HurtVoiceSound)도 재생
	// 본인 전용 설정과 무관하게 모든 화면에서 들림 (본인은 2D, 다른 사람은 그 위치에서 3D)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	bool bPlayTargetHurtVoice = false;

	// 켜면 목록의 소리를 무작위 하나가 아니라 전부 동시에 재생 (여러 층을 겹친 폭발음 등)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	bool bLayerAllSounds = false;

private:
	void PlayTargetHurtVoice(AActor* MyTarget) const;

	bool PlayOne(const TArray<TObjectPtr<USoundBase>>& Sounds, AActor* MyTarget, const FGameplayCueParameters& Parameters) const;
};
