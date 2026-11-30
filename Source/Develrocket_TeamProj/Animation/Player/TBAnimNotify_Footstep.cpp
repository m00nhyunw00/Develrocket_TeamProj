#include "Animation/Player/TBAnimNotify_Footstep.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void UTBAnimNotify_Footstep::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!IsValid(MeshComp) || Sounds.IsEmpty())
	{
		return;
	}

	// [이해] 에디터 애니메이션 미리보기에는 캐릭터가 없으므로 검사 없이 재생 (작업자가 타이밍을 들어볼 수 있게)
	if (const ACharacter* Character = Cast<ACharacter>(MeshComp->GetOwner()))
	{
		// 웅크리기(Ctrl) 중에는 무음 — bIsCrouched는 다른 클라이언트에도 복제됨
		if (Character->bIsCrouched)
		{
			return;
		}

		// 점프·낙하 중 블렌드로 섞여 들어온 발소리는 무시
		const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (Movement && !Movement->IsMovingOnGround())
		{
			return;
		}
	}

	USoundBase* Sound = Sounds[FMath::RandRange(0, Sounds.Num() - 1)].Get();
	if (!IsValid(Sound))
	{
		return;
	}

	const FVector Location = (!FootBone.IsNone() && MeshComp->DoesSocketExist(FootBone))
		? MeshComp->GetSocketLocation(FootBone)
		: MeshComp->GetComponentLocation();
	const float Pitch = 1.0f + FMath::FRandRange(-PitchVariance, PitchVariance);

	// [이해] 3인칭 메시는 소유자 화면에서 숨겨져도 애니메이션이 돌아서 본인에게도 한 번만 들림
	UGameplayStatics::PlaySoundAtLocation(MeshComp, Sound, Location, VolumeMultiplier, Pitch);
}

FString UTBAnimNotify_Footstep::GetNotifyName_Implementation() const
{
	return FootBone.IsNone() ? TEXT("Footstep") : FString::Printf(TEXT("Footstep (%s)"), *FootBone.ToString());
}
