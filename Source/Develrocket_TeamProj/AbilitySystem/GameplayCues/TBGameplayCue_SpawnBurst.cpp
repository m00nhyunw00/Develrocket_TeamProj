#include "TBGameplayCue_SpawnBurst.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"

UTBGameplayCue_SpawnBurst::UTBGameplayCue_SpawnBurst()
{
	GameplayCueTag = TBGameplayTags::GameplayCue_Player_Spawn;
}

bool UTBGameplayCue_SpawnBurst::HandlesEvent(EGameplayCueEvent::Type EventType) const
{
	return EventType == EGameplayCueEvent::Executed;
}

bool UTBGameplayCue_SpawnBurst::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	// 전용 서버에서는 시각 컴포넌트 생성 제외
	if (!IsValid(MyTarget) || MyTarget->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	if (SpawnSound)
	{
		UGameplayStatics::PlaySoundAtLocation(MyTarget, SpawnSound, MyTarget->GetActorLocation());
	}

	if (!SpawnSystem)
	{
		return false;
	}

	UWorld* World = MyTarget->GetWorld();
	const ACharacter* Character = Cast<ACharacter>(MyTarget);
	USceneComponent* AttachTo = Character ? Character->GetMesh() : MyTarget->GetRootComponent();
	if (!World || !AttachTo)
	{
		return false;
	}

	// bAutoDestroy: 생성을 멈춘 뒤 남은 입자가 모두 사라지면 컴포넌트 자동 삭제
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(SpawnSystem, AttachTo, SocketName,
		LocationOffset, RotationOffset, EAttachLocation::KeepRelativeOffset, /*bAutoDestroy=*/true);
	if (!Effect)
	{
		return false;
	}
	Effect->SetRelativeScale3D(EffectScale);

	// 루프 이펙트도 한 번으로 끝나도록 PlayDuration 뒤 새 입자 생성만 멈춤
	// (캐릭터가 먼저 사라지면 붙어 있던 컴포넌트도 함께 정리되어 람다가 실행되지 않음)
	FTimerHandle StopHandle;
	World->GetTimerManager().SetTimer(StopHandle, FTimerDelegate::CreateWeakLambda(Effect, [Effect]()
	{
		Effect->Deactivate();
	}), PlayDuration, false);

	return true;
}
