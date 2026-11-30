#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_TBTimedSound.generated.h"

class USoundBase;

// 노티파이 구간 동안만 재생되는 사운드 (예: 재장전 중 피가 빨려 들어가는 소리)
// [이해] 기본 PlaySound 노티파이는 소리 길이만큼 끝까지 재생되지만, 이건 구간 끝에서 페이드아웃함
// [이해] 몽타주가 중간에 끊겨도(캔슬·피격) NotifyEnd가 호출되어 소리가 같이 멈춤
UCLASS(meta = (DisplayName = "TB Timed Sound"))
class DEVELROCKET_TEAMPROJ_API UANS_TBTimedSound : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

	// 구간 동안 재생할 소리 (구간보다 짧으면 사운드 에셋의 Looping을 켜야 끝까지 이어짐)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> Sound;

	// 소리를 붙일 소켓/본, 비어 있으면 메시 원점
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	FName AttachName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInTime = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.2f;

private:
	// [이해] 노티파이 객체는 같은 몽타주를 재생하는 모든 캐릭터가 공유하므로,
	//        재생한 오디오 컴포넌트를 멤버로 들고 있지 않고 메시에 붙은 자식 중 이 태그로 찾음
	FName GetComponentTag() const;
};
