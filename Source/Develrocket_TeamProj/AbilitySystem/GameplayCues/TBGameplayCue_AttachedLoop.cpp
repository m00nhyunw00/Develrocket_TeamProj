#include "AbilitySystem/GameplayCues/TBGameplayCue_AttachedLoop.h"

#include "Character/Player/TBPlayer.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

ATBGameplayCue_AttachedLoop::ATBGameplayCue_AttachedLoop(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    // 큐 제거 직후 GAS가 큐 액터를 회수하도록 설정
    bAutoDestroyOnRemove = true;
    AutoDestroyDelay = 0.0f;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

bool ATBGameplayCue_AttachedLoop::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
    Super::WhileActive_Implementation(MyTarget, Parameters);

    // 자기 강화와 아군에게 받은 강화 모두 효과를 받은 캐릭터에 표시
    ACharacter* Character = Cast<ACharacter>(MyTarget);
    // 이펙트·소리 중 하나만 지정돼도 동작, 소리 전용·이펙트 전용 Cue 허용
    if (!IsValid(Character) || GetNetMode() == NM_DedicatedServer || (!IsValid(LoopSystem) && !IsValid(LoopSound)))
    {
        return false;
    }

    // 같은 큐가 다시 활성화되면 이전 종료 예약 취소
    GetWorld()->GetTimerManager().ClearTimer(FinishTimerHandle);

    // 종료 연출 도중 다시 켜지면 이전 연출을 정리하고 새 효과 시작
    if (bFadingOut)
    {
        StopLoopEffect();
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

    // 소리를 이펙트와 같은 메시·소켓에 부착해 캐릭터 추적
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
    if (IsValid(ActiveEffect) && FMath::IsFinite(EffectFadeOutDuration) && EffectFadeOutDuration > 0.0f)
    {
        // 강화 상태와 무관한 짧은 시각적 마무리, 입자 수명 연장 방지
        bFadingOut = true;
        EffectFadeElapsed = 0.0f;
        AutoDestroyDelay = EffectFadeOutDuration + 0.05f;
        SetActorTickEnabled(true);
        StopLoopSound();
    }
    else
    {
        AutoDestroyDelay = 0.0f;
        StopLoopEffect();
    }
    Super::OnRemove_Implementation(MyTarget, Parameters);
    return true;
}

void ATBGameplayCue_AttachedLoop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bFadingOut)
    {
        return;
    }

    EffectFadeElapsed += FMath::Max(DeltaSeconds, 0.0f);
    const float Alpha = FMath::Clamp(EffectFadeElapsed / EffectFadeOutDuration, 0.0f, 1.0f);
    if (IsValid(ActiveEffect))
    {
        // 전용 머티리얼에서 1 - Alpha를 밝기·투명도에 곱해 부드럽게 소멸
        ActiveEffect->SetCustomPrimitiveDataFloat(0, Alpha);
    }

    if (Alpha >= 1.0f || !IsValid(ActiveEffect))
    {
        StopLoopEffect();
    }
}

void ATBGameplayCue_AttachedLoop::StopLoopEffect()
{
    bFadingOut = false;
    EffectFadeElapsed = 0.0f;
    SetActorTickEnabled(false);
    if (IsValid(ActiveEffect))
    {
        ActiveEffect->DestroyComponent();
    }

    ActiveEffect = nullptr;

    // Remove·Recycle·EndPlay 공통 정리 경로에서 소리도 함께 정지
    StopLoopSound();
}

void ATBGameplayCue_AttachedLoop::StartLoopSound(USceneComponent* AttachTo)
{
    // 소리 미지정·이미 재생 중이면 중복 재생 방지
    if (!IsValid(LoopSound.Get()) || IsValid(ActiveSound) || !IsValid(AttachTo))
    {
        return;
    }

    // OnRemove에서 정지할 수 있도록 오디오 컴포넌트 보관, 캐릭터 제거 시 함께 정지
    ActiveSound = UGameplayStatics::SpawnSoundAttached(
        LoopSound.Get(), AttachTo, SocketName,
        LocationOffset, EAttachLocation::KeepRelativeOffset,
        /*bStopWhenAttachedToDestroyed=*/true);
}

void ATBGameplayCue_AttachedLoop::StopLoopSound()
{
    if (IsValid(ActiveSound))
    {
        // 급격한 끊김 방지용 짧은 페이드아웃, 컴포넌트는 bAutoDestroy로 자동 정리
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
