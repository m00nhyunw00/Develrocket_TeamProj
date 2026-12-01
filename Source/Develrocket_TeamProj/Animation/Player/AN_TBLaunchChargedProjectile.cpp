#include "Animation/Player/AN_TBLaunchChargedProjectile.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_ChargedProjectile.h"
#include "Animation/AnimMontage.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"

void UAN_TBLaunchChargedProjectile::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
    Super::Notify(MeshComp, Animation, EventReference);
    ATBPlayer* Player = IsValid(MeshComp) ? Cast<ATBPlayer>(MeshComp->GetOwner()) : nullptr;
    if (!IsValid(Player) || MeshComp != Player->GetMesh()) return;

    UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
    if (!IsValid(ASC) || ASC->GetAvatarActor() != Player) return;
    UTBGameplayAbility_ChargedProjectile* Ability = Cast<UTBGameplayAbility_ChargedProjectile>(ASC->GetAnimatingAbility());
    if (!IsValid(Ability) || !Ability->IsActive() || Ability->GetAvatarActorFromActorInfo() != Player
        || Ability->GetCurrentMontage() != Animation) return;

    // 소유 클라이언트는 연출·취소 시점만 예측하며 실제 생성은 어빌리티의 서버 분기에서 처리
    Ability->LaunchChargedProjectileFromNotify();
}

FString UAN_TBLaunchChargedProjectile::GetNotifyName_Implementation() const
{
    return TEXT("Launch Charged Projectile");
}
