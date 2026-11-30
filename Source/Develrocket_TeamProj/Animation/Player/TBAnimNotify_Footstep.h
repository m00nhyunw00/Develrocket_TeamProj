#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TBAnimNotify_Footstep.generated.h"

class USoundBase;

// 이동 애니메이션의 발 착지 프레임에 배치하는 발소리
// 웅크리기·공중 상태 제외로 블렌드 중 섞여 들어온 발소리 차단
// 무작위 샘플과 피치 변화로 반복감 완화, 캐릭터별 신발 소리는 각 애니메이션의 Sounds 목록으로 구분
UCLASS(meta = (DisplayName = "TB Footstep"))
class DEVELROCKET_TEAMPROJ_API UTBAnimNotify_Footstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	// 재생 시 무작위 선택 후보, 감쇠·동시 재생 제한은 사운드 에셋 설정 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TArray<TObjectPtr<USoundBase>> Sounds;

	// 소리 위치로 쓸 발 본, 비어 있으면 메시 위치
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FName FootBone = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	// 재생마다 기본 피치 기준 ±PitchVariance 범위의 무작위 변화
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float PitchVariance = 0.05f;
};
