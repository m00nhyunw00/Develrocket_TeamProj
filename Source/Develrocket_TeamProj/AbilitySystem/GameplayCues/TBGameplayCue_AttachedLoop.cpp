#include "AbilitySystem/GameplayCues/TBGameplayCue_AttachedLoop.h"

#include "Character/Player/TBPlayer.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

ATBGameplayCue_AttachedLoop::ATBGameplayCue_AttachedLoop(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    // 큐 제거 직후 GAS가 큐 액터를 회수하도록 설정
    bAutoDestroyOnRemove = true;
    AutoDestroyDelay = 0.0f;
}

bool ATBGameplayCue_AttachedLoop::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
    Super::WhileActive_Implementation(MyTarget, Parameters);

    // 자기 강화와 아군에게 받은 강화 모두 효과를 받은 캐릭터에 표시
    ACharacter* Character = Cast<ACharacter>(MyTarget);
    // 이펙트와 소리 중 하나만 지정돼도 동작 (소리 전용 / 이펙트 전용 Cue 모두 허용)
    if (!IsValid(Character) || GetNetMode() == NM_DedicatedServer || (!IsValid(LoopSystem) && !IsValid(LoopSound)))
    {
        return false;
    }

    // 같은 큐에 활성 이벤트가 다시 들어왔을 때 중복 생성 방지
    if (IsValid(ActiveEffect) || IsValid(ActiveSound))
    {
        return true;
    }

    // 원격 플레이어와 몬스터는 전신 메시, 본인 플레이어는 1인칭 팔 메시
    USkeletalMeshComponent* Mesh = Character->GetMesh();
    const ATBPlayer* Player = Cast<ATBPlayer>(Character);
    if (Player && Player->IsPlayerControlled() && Player->IsLocallyControlled())
    {
        Mesh = Player->GetFirstPersonMesh();
    }

    if (!IsValid(Mesh) || (!SocketName.IsNone() && !Mesh->DoesSocketExist(SocketName)))
    {
        return false;
    }

    // 소리는 이펙트와 같은 메시·소켓에 붙여 캐릭터를 따라다니게 함
    StartLoopSound(Mesh);

    if (IsValid(LoopSystem))
    {
        ActiveEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(
            LoopSystem.Get(), Mesh, SocketName,
            LocationOffset, RotationOffset, EffectScale,
            EAttachLocation::KeepRelativeOffset,
            /*bAutoDestroy=*/false, ENCPoolMethod::None,
            /*bAutoActivate=*/true, /*bPreCullCheck=*/false);
    }

    return IsValid(ActiveEffect) || IsValid(ActiveSound);
}

bool ATBGameplayCue_AttachedLoop::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
    StopLoopEffect();
    Super::OnRemove_Implementation(MyTarget, Parameters);
    return true;
}

void ATBGameplayCue_AttachedLoop::StopLoopEffect()
{
    if (IsValid(ActiveEffect))
    {
        ActiveEffect->DestroyComponent();
    }

    ActiveEffect = nullptr;

    // Remove·Recycle·EndPlay 모두 이 함수를 거치므로 소리도 여기서 함께 정지
    StopLoopSound();
}

void ATBGameplayCue_AttachedLoop::StartLoopSound(USceneComponent* AttachTo)
{
    // 소리가 없거나 이미 재생 중이면 중복 재생하지 않음
    if (!IsValid(LoopSound.Get()) || IsValid(ActiveSound) || !IsValid(AttachTo))
    {
        return;
    }

    // [이해] 반환된 컴포넌트를 보관해야 OnRemove에서 끌 수 있음 (PlaySoundAtLocation은 끌 수 없음)
    // [이해] bStopWhenAttachedToDestroyed: 캐릭터가 사라지면 소리도 같이 정지
    // [이해] 반복 여부는 사운드 에셋의 Looping 설정을 따름
    ActiveSound = UGameplayStatics::SpawnSoundAttached(
        LoopSound.Get(), AttachTo, SocketName,
        LocationOffset, EAttachLocation::KeepRelativeOffset,
        /*bStopWhenAttachedToDestroyed=*/true);
}

void ATBGameplayCue_AttachedLoop::StopLoopSound()
{
    if (IsValid(ActiveSound))
    {
        // 뚝 끊기지 않도록 짧게 페이드아웃, 자동 정리(bAutoDestroy)로 컴포넌트는 스스로 사라짐
        ActiveSound->FadeOut(0.2f, 0.0f);
    }

    ActiveSound = nullptr;
}

bool ATBGameplayCue_AttachedLoop::Recycle()
{
    StopLoopEffect();
    return Super::Recycle();
}

void ATBGameplayCue_AttachedLoop::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopLoopEffect();
    Super::EndPlay(EndPlayReason);
}