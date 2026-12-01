#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_TBRollStealth.generated.h"

// 구르기 몽타주의 지정 프레임에서 서버 은신 시작
UCLASS(meta = (DisplayName = "Roll Stealth Start"))
class DEVELROCKET_TEAMPROJ_API UAN_TBRollStealth : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
