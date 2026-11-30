#include "Animation/Monster/TBAnimNotify_AnasimusPoisonFire.h"

#include "AbilitySystem/Abilities/Monster/TBGameplayAbility_Anasimus_PoisonShot.h"
#include "AbilitySystemComponent.h"
#include "Character/Monster/TBMonster.h"
#include "Components/SkeletalMeshComponent.h"

UTBAnimNotify_AnasimusPoisonFire::UTBAnimNotify_AnasimusPoisonFire()
{
    bIsNativeBranchingPoint = true;
}

void UTBAnimNotify_AnasimusPoisonFire::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& EventReference)
{
    Super::Notify(MeshComp, Animation, EventReference);
    const ATBMonster* Monster = MeshComp ? Cast<ATBMonster>(MeshComp->GetOwner()) : nullptr;
    if (!IsValid(Monster) || !Monster->HasAuthority() || Monster->GetMesh() != MeshComp)
    {
        return;
    }

    const UAbilitySystemComponent* ASC = Monster->GetAbilitySystemComponent();
    if (auto* Shot = ASC ? Cast<UTBGameplayAbility_Anasimus_PoisonShot>(ASC->GetAnimatingAbility()) : nullptr)
    {
        Shot->FireFromNotify(Animation);
    }
}
