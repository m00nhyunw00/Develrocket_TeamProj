#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_TBLaunchChargedProjectile.generated.h"

// 발사 몽타주의 손 포즈가 갱신된 시점에 차징 투사체 발사
UCLASS(meta = (DisplayName = "Launch Charged Projectile"))
class DEVELROCKET_TEAMPROJ_API UAN_TBLaunchChargedProjectile : public UAnimNotify
{
    GENERATED_BODY()

public:
    virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
    virtual FString GetNotifyName_Implementation() const override;
};
