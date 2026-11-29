#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Interaction.h"
#include "TBGameplayAbility_Drain.generated.h"

class ATBPlayer;
class ULevelSequence;
class ULevelSequencePlayer;
class ALevelSequenceActor;

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBGameplayAbility_Drain : public UTBGameplayAbility_Interaction
{
	GENERATED_BODY()

public:
	UTBGameplayAbility_Drain();

protected:
	virtual bool CanStartInteraction(const FGameplayAbilityActorInfo* ActorInfo, AActor* Target) const override;
	virtual bool PrepareInteraction(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, AActor* Target) override;
	virtual void CleanupInteraction(const FGameplayAbilityActorInfo* ActorInfo, AActor* Target) override;

	// 흡혈 중 소유 클라이언트에서만 재생할 카메라 전용 레벨 시퀀스
	UPROPERTY(EditDefaultsOnly, Category = "Cutscene")
	TObjectPtr<ULevelSequence> DrainCameraSequence;

	// 시퀀스 제작 레벨에서 뱀파이어가 서 있던 Transform (카메라 키 원점 보정용)
	UPROPERTY(EditDefaultsOnly, Category = "Cutscene")
	FTransform CameraAuthoredOrigin = FTransform(FRotator::ZeroRotator, FVector(-71.242758, 5.067547, 87.500111));

private:
	// 흡혈 시작 전 기존 전투 어빌리티 취소와 이동 입력 정리
	bool PrepareDrainInput(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo);

	// 현재 플레이어 위치·방향 기준으로 카메라 시퀀스 재생
	void StartDrainCamera(ATBPlayer* Player);

	// 재생 중인 카메라 시퀀스 정지 및 시퀀스 액터 제거
	void StopDrainCamera();

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> CutscenePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> CutsceneActor;

	// 컷신 시점으로 바꾼 플레이어 (정리 시 1인칭 표시 복귀용)
	TWeakObjectPtr<ATBPlayer> CutsceneCharacter;
};