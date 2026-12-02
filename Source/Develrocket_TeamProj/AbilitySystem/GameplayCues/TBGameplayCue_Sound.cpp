#include "AbilitySystem/GameplayCues/TBGameplayCue_Sound.h"

#include "Audio/TBAudioTypes.h"
#include "Character/Player/TBPlayer.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

bool UTBGameplayCue_Sound::HandlesEvent(EGameplayCueEvent::Type EventType) const
{
	return EventType == EGameplayCueEvent::Executed
		|| EventType == EGameplayCueEvent::OnActive
		|| EventType == EGameplayCueEvent::Removed;
}

bool UTBGameplayCue_Sound::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	if (bPlayTargetHurtVoice)
	{
		PlayTargetHurtVoice(MyTarget);
	}
	return PlayOne(ExecuteSounds, MyTarget, Parameters);
}

void UTBGameplayCue_Sound::PlayTargetHurtVoice(AActor* MyTarget) const
{
	ATBPlayer* Player = Cast<ATBPlayer>(MyTarget);
	if (!Player || Player->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	USoundBase* Voice = Player->ConsumeHurtVoice();
	if (!Voice)
	{
		return;
	}
	if (Player->IsLocallyControlled())
	{
		UGameplayStatics::PlaySound2D(Player, Voice);
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(Player, Voice, Player->GetActorLocation());
	}
}

bool UTBGameplayCue_Sound::OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	return PlayOne(ActiveSounds, MyTarget, Parameters);
}

bool UTBGameplayCue_Sound::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	return PlayOne(RemoveSounds, MyTarget, Parameters);
}

bool UTBGameplayCue_Sound::PlayOne(const TArray<TObjectPtr<USoundBase>>& Sounds, AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	if (!IsValid(MyTarget) || MyTarget->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	const APawn* Pawn = Cast<APawn>(MyTarget);
	const bool bLocalOwner = Pawn && Pawn->IsLocallyControlled();
	if (bLocalOwnerOnly && !bLocalOwner)
	{
		return false;
	}

	// 겹치기 모드면 전부, 아니면 무작위 하나
	TArray<USoundBase*> ToPlay;
	if (bLayerAllSounds)
	{
		for (USoundBase* Each : Sounds)
		{
			if (Each) ToPlay.Add(Each);
		}
	}
	else if (USoundBase* Picked = TBAudio::PickRandom(Sounds))
	{
		ToPlay.Add(Picked);
	}
	if (ToPlay.IsEmpty())
	{
		return false;
	}

	const float Pitch = FMath::FRandRange(FMath::Min(PitchMin, PitchMax), FMath::Max(PitchMin, PitchMax));
	// 발동 위치가 넘어오면 그 위치(블러드 펄스 중심, 거미 폭발 지점 등), 없으면 대상 위치
	const FVector Location = Parameters.Location.IsNearlyZero() ? MyTarget->GetActorLocation() : FVector(Parameters.Location);
	for (USoundBase* Sound : ToPlay)
	{
		if (bLocalOwner && bPlay2DForLocalOwner)
		{
			UGameplayStatics::PlaySound2D(MyTarget, Sound, VolumeMultiplier, Pitch);
		}
		else
		{
			UGameplayStatics::PlaySoundAtLocation(MyTarget, Sound, Location, VolumeMultiplier, Pitch);
		}
	}
	return true;
}
