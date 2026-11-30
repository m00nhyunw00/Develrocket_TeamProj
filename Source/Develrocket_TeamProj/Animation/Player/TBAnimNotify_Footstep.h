#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TBAnimNotify_Footstep.generated.h"

class USoundBase;

// 이동 애니메이션의 발이 닿는 프레임에 배치하는 발소리
// [이해] 웅크린 상태(Ctrl)와 공중에서는 재생하지 않음 → 서기/웅크리기 블렌드 중에 발소리가 새어 나오지 않음
// [이해] 여러 샘플 중 무작위 + 피치 흔들기로 같은 소리 반복감을 줄임
// [협업] 캐릭터별 신발 소리는 각 캐릭터의 이동 애니메이션에 배치한 이 노티파이의 Sounds 목록으로 구분
UCLASS(meta = (DisplayName = "TB Footstep"))
class DEVELROCKET_TEAMPROJ_API UTBAnimNotify_Footstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	// 매번 이 중 하나를 무작위로 재생 (감쇠·동시 재생 제한은 사운드 에셋 설정을 따름)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TArray<TObjectPtr<USoundBase>> Sounds;

	// 소리를 낼 발 본 (예: foot_l, foot_r). 비어 있으면 메시 위치
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FName FootBone = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	// 재생할 때마다 1 ± PitchVariance 범위에서 피치를 흔듦
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float PitchVariance = 0.05f;
};
