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

	// 캐릭터를 따라다니도록 메시에 붙여 재생, 메시가 사라지면 소리도 정지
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
		// 복사본으로 순회 — 페이드 중 정리되며 자식 목록이 바뀔 수 있음
		const TArray<TObjectPtr<USceneComponent>> Children = MeshComp->GetAttachChildren();
		for (USceneComponent* Child : Children)
		{
			UAudioComponent* Audio = Cast<UAudioComponent>(Child);
			if (IsValid(Audio) && Audio->ComponentHasTag(Tag))
			{
				// 태그를 먼저 지워 다음 재장전이 겹쳐 시작돼도 새 소리는 건드리지 않게 함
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
