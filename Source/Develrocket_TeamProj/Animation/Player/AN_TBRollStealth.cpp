#include "Animation/Player/AN_TBRollStealth.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Roll.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"

void UAN_TBRollStealth::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!IsValid(MeshComp)) return;
	ATBPlayer* Player = Cast<ATBPlayer>(MeshComp->GetOwner());
	// 같은 몽타주를 재생하는 1인칭 메시와 클라이언트의 중복 실행 제외
	if (!IsValid(Player) || !Player->HasAuthority() || MeshComp != Player->GetMesh()) return;

	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	if (!IsValid(ASC) || ASC->GetAvatarActor() != Player) return;

	UTBGameplayAbility_Roll* Roll = Cast<UTBGameplayAbility_Roll>(ASC->GetAnimatingAbility());
	if (!IsValid(Roll) || !Roll->IsActive() || Roll->GetAvatarActorFromActorInfo() != Player) return;

	Roll->StartRollStealth();
}

FString UAN_TBRollStealth::GetNotifyName_Implementation() const
{
	return TEXT("Roll Stealth Start");
}
