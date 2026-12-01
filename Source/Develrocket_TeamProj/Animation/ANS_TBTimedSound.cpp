#include "Animation/ANS_TBTimedSound.h"

#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void UANS_TBTimedSound::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (!IsValid(MeshComp) || !IsValid(Sound.Get()))
	{
		return;
	}

	// 캐릭터를 따라가도록 메시에 부착, 메시 제거 시 함께 정지
	UAudioComponent* Audio = UGameplayStatics::SpawnSoundAttached(
		Sound.Get(), MeshComp, AttachName, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
		/*bStopWhenAttachedToDestroyed=*/true, VolumeMultiplier, 1.0f, 0.0f,
		nullptr, nullptr, /*bAutoDestroy=*/true);
	if (!Audio)
	{
		return;
	}

	Audio->ComponentTags.Add(GetComponentTag());
	if (FadeInTime > 0.0f)
	{
		Audio->FadeIn(FadeInTime, VolumeMultiplier);
	}
}

void UANS_TBTimedSound::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (IsValid(MeshComp))
	{
		const FName Tag = GetComponentTag();
		// 페이드 중 정리로 자식 목록이 바뀔 수 있어 복사본으로 순회
		const TArray<TObjectPtr<USceneComponent>> Children = MeshComp->GetAttachChildren();
		for (USceneComponent* Child : Children)
		{
			UAudioComponent* Audio = Cast<UAudioComponent>(Child);
			if (IsValid(Audio) && Audio->ComponentHasTag(Tag))
			{
				// 태그를 먼저 제거해 겹쳐 시작된 다음 구간의 새 소리는 제외
				Audio->ComponentTags.Remove(Tag);
				Audio->FadeOut(FadeOutTime, 0.0f);
			}
		}
	}

	Super::NotifyEnd(MeshComp, Animation, EventReference);
}

FString UANS_TBTimedSound::GetNotifyName_Implementation() const
{
	return IsValid(Sound.Get()) ? FString::Printf(TEXT("Timed Sound (%s)"), *Sound->GetName()) : TEXT("Timed Sound");
}

FName UANS_TBTimedSound::GetComponentTag() const
{
	// 노티파이 인스턴스마다 고유한 태그
	return FName(*FString::Printf(TEXT("TBTimedSound_%u"), GetUniqueID()));
}
