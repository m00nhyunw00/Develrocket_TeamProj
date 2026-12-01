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

	// 캐릭터가 없는 에디터 미리보기는 상태 검사 없이 재생해 타이밍 확인 허용
	if (const ACharacter* Character = Cast<ACharacter>(MeshComp->GetOwner()))
	{
		// 웅크리기 중 무음, bIsCrouched는 다른 클라이언트에도 복제
		if (Character->bIsCrouched)
		{
			return;
		}

		// 점프·낙하 중 블렌드로 섞여 들어온 발소리 무시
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

	// 3인칭 메시는 소유자 화면에서 숨겨져도 애니메이션이 갱신되어 본인에게도 한 번만 재생
	UGameplayStatics::PlaySoundAtLocation(MeshComp, Sound, Location, VolumeMultiplier, Pitch);
}

FString UTBAnimNotify_Footstep::GetNotifyName_Implementation() const
{
	return FootBone.IsNone() ? TEXT("Footstep") : FString::Printf(TEXT("Footstep (%s)"), *FootBone.ToString());
}
