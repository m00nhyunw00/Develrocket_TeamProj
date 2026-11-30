#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TBAnimNotify_AnasimusPoisonFire.generated.h"

UCLASS(meta = (DisplayName = "Anasimus Poison Fire"))
class DEVELROCKET_TEAMPROJ_API UTBAnimNotify_AnasimusPoisonFire : public UAnimNotify
{
    GENERATED_BODY()

public:
    UTBAnimNotify_AnasimusPoisonFire();
    virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
        const FAnimNotifyEventReference& EventReference) override;
};
