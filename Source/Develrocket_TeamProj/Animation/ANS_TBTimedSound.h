#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_TBTimedSound.generated.h"

class USoundBase;

// 노티파이 구간 동안만 재생하는 사운드 (예: 재장전 중 흡입음)
// 기본 PlaySound와 달리 구간 끝에서 페이드아웃, 몽타주 중단(캔슬·피격) 시에도 NotifyEnd로 함께 정지
UCLASS(meta = (DisplayName = "TB Timed Sound"))
class DEVELROCKET_TEAMPROJ_API UANS_TBTimedSound : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	// 구간 동안 재생할 소리, 구간보다 짧은 소리는 에셋의 Looping 설정 필요
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> Sound;

	// 소리를 붙일 소켓·본, 비어 있으면 메시 원점
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	FName AttachName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInTime = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.2f;

private:
	// 노티파이 객체는 같은 몽타주를 쓰는 모든 캐릭터가 공유하므로 컴포넌트를 멤버로 보관하지 않고 메시 자식에서 태그로 조회
	FName GetComponentTag() const;
};
