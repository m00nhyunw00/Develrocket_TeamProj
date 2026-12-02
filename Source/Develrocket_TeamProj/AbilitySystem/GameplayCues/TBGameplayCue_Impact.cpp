#include "TBGameplayCue_Impact.h"
#include "Character/Player/TBPlayer.h"

#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundBase.h"

UTBGameplayCue_Impact::UTBGameplayCue_Impact()
{
    // 상위 Gameplay Cue 태그에 등록된 연출의 중복 실행 방지
    IsOverride = true;
}

bool UTBGameplayCue_Impact::HandlesEvent(EGameplayCueEvent::Type EventType) const
{
    return EventType == EGameplayCueEvent::Executed;
}

bool UTBGameplayCue_Impact::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
    // 전용 서버에서는 시각 컴포넌트 생성 제외
    if (!IsValid(MyTarget) || !MyTarget->GetWorld() || MyTarget->GetNetMode() == NM_DedicatedServer)
    {
        return false;
    }

    const FVector ImpactLocation = Parameters.Location;
    const FVector ImpactNormal = FVector(Parameters.Normal).GetSafeNormal();
    if (ImpactLocation.ContainsNaN() || ImpactNormal.ContainsNaN() || ImpactNormal.IsNearlyZero())
    {
        return false;
    }

    const FVector SpawnLocation = ImpactLocation + ImpactNormal * SurfaceOffset;
    const bool bAttackSpawned = SpawnAttackParticle(MyTarget, Parameters, SpawnLocation, ImpactNormal);
    const bool bTargetSpawned = SpawnParticle(MyTarget, TargetBloodSystem.Get(), SpawnLocation, ImpactNormal, TargetBloodColor, Parameters);
    bool bSpawned = bAttackSpawned || bTargetSpawned;

    // 데칼 유무와 무관하게 재생되도록 데칼 처리 전 호출
    PlayImpactSound(MyTarget, Parameters, SpawnLocation);

    if (!IsValid(DecalMaterial.Get()))
    {
        return bSpawned;
    }

    const FRotator DecalRotation = GetDecalRotation(Parameters, ImpactNormal);
    const float HoldTime = FMath::Max(0.0f, DecalHoldTime);
    const float FadeTime = FMath::Max(0.01f, DecalFadeDuration);
    UDecalComponent* Decal = nullptr;

    if (bAttachDecalToHitBone)
    {
        // 실제 피격 메시와 본은 공격자의 MyTarget이 아닌 HitResult에서 확인
        const FHitResult* HitResult = Parameters.EffectContext.GetHitResult();
        USkeletalMeshComponent* HitMesh = HitResult ? Cast<USkeletalMeshComponent>(HitResult->GetComponent()) : nullptr;
        if (!IsValid(HitMesh) || HitResult->BoneName.IsNone() || HitMesh->GetBoneIndex(HitResult->BoneName) == INDEX_NONE)
        {
            return bSpawned;
        }

        // 생명체의 움직임을 따라가도록 충돌한 본에 부착
        Decal = UGameplayStatics::SpawnDecalAttached(DecalMaterial.Get(), DecalSize, HitMesh, HitResult->BoneName, SpawnLocation, DecalRotation, EAttachLocation::KeepWorldPosition, HoldTime + FadeTime);
    }
    else
    {
        Decal = UGameplayStatics::SpawnDecalAtLocation(MyTarget, DecalMaterial.Get(), DecalSize, SpawnLocation, DecalRotation, HoldTime + FadeTime);
    }

    if (IsValid(Decal))
    {
        // 월드 자국과 본 부착 상처에 Cue BP별 화면 크기 페이드 설정 적용
        Decal->SetFadeScreenSize(FMath::Max(0.0f, DecalFadeScreenSize));

        // 풀 재사용 시 피격 데칼만 식별할 수 있도록 표시
        Decal->ComponentTags.AddUnique(FName(TEXT("TB.HitImpactDecal")));
        if (UMaterialInstanceDynamic* Material = Decal->CreateDynamicMaterialInstance())
        {
            Material->SetVectorParameterValue(TEXT("BloodColor"), TargetBloodColor);
        }

        // 페이드 종료 시 데칼 소유 액터의 삭제 방지
        Decal->SetFadeOut(HoldTime, FadeTime, false);
        bSpawned = true;
    }

    return bSpawned;
}

void UTBGameplayCue_Impact::PlayImpactSound(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SoundLocation) const
{
    // 사운드 미지정 Cue는 시각 연출만 재생
    if (!IsValid(ImpactSound.Get()))
    {
        return;
    }

    // 공격자가 명중 피드백 소리를 끈 캐릭터(아마나이)면 소리만 생략, 이펙트는 그대로
    if (const ATBPlayer* Attacker = Cast<ATBPlayer>(Parameters.Instigator.Get()); Attacker && !Attacker->ShouldPlayHitFeedbackSounds())
    {
        return;
    }

    // 짧고 위치가 고정된 피격음이라 컴포넌트 없이 일회성 재생, 전용 서버 검사는 OnExecute에서 처리
    UGameplayStatics::PlaySoundAtLocation(MyTarget, ImpactSound.Get(), SoundLocation);
}

bool UTBGameplayCue_Impact::SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const
{
    return false;
}

FRotator UTBGameplayCue_Impact::GetParticleRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    return ImpactNormal.Rotation();
}

FRotator UTBGameplayCue_Impact::GetDecalRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
    return (-ImpactNormal).Rotation();
}

void UTBGameplayCue_Impact::ConfigureParticle(UNiagaraComponent& Particle, const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const
{
}

bool UTBGameplayCue_Impact::SpawnParticle(AActor* MyTarget, UNiagaraSystem* System, const FVector& SpawnLocation, const FVector& ImpactNormal, const FLinearColor& Color, const FGameplayCueParameters& Parameters) const
{
    if (!IsValid(System))
    {
        return false;
    }

    UNiagaraComponent* Particle = UNiagaraFunctionLibrary::SpawnSystemAtLocation(MyTarget, System, SpawnLocation, GetParticleRotation(Parameters, ImpactNormal), FVector::OneVector, true, false, ENCPoolMethod::None, false);
    if (!IsValid(Particle))
    {
        return false;
    }

    Particle->SetVariableLinearColor(TEXT("User.BloodColor"), Color);
    Particle->SetVariableVec3(TEXT("User.ImpactNormal"), ImpactNormal);
    ConfigureParticle(*Particle, Parameters, ImpactNormal);
    Particle->Activate(true);
    return true;
}
