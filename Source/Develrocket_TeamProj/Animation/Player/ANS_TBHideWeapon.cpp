#include "Animation/Player/ANS_TBHideWeapon.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Character/Player/TBPlayer.h"

void UANS_TBHideWeapon::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	SetWeaponsHidden(MeshComp, true);
}

void UANS_TBHideWeapon::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	
	if (const ATBPlayer* Player = MeshComp ? Cast<ATBPlayer>(MeshComp->GetOwner()) : nullptr)
	{
		if (Player->IsDead())
		{
			return;
		}
	}
	SetWeaponsHidden(MeshComp, false);
}

void UANS_TBHideWeapon::SetWeaponsHidden(USkeletalMeshComponent* MeshComp, bool bHidden)
{
	if (!MeshComp)
	{
		return;
	}
	
	for (USceneComponent* Child : MeshComp -> GetAttachChildren())
	{
		if (UStaticMeshComponent* Weapon = Cast<UStaticMeshComponent>(Child))
		{
			Weapon->SetHiddenInGame(bHidden);
		}
	}

	// 전신 메시 안에 포함된 무기(예: 아마나이 쌍검)는 컴포넌트가 아니라 본이라서 본 단위로 숨김
	const ATBPlayer* Player = Cast<ATBPlayer>(MeshComp->GetOwner());
	if (!Player || Player->GetMesh() != MeshComp)
	{
		return;
	}
	for (const FName& Bone : Player->GetWeaponBonesToHide())
	{
		if (MeshComp->GetBoneIndex(Bone) == INDEX_NONE)
		{
			continue;
		}
		if (bHidden)
		{
			MeshComp->HideBoneByName(Bone, EPhysBodyOp::PBO_None);
		}
		else
		{
			MeshComp->UnHideBoneByName(Bone);
		}
	}
}

