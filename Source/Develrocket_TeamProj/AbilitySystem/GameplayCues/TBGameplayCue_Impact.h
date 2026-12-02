#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Static.h"
#include "TBGameplayCue_Impact.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UMaterialInterface;
class USoundBase;

// 타격 방식과 무관한 피격 파티클·혈액색·데칼 처리
UCLASS(Abstract, Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_Impact : public UGameplayCueNotify_Static
{
    GENERATED_BODY()

public:
    UTBGameplayCue_Impact();

    // 순간 피격 연출에 해당하는 Executed 이벤트만 허용
    virtual bool HandlesEvent(EGameplayCueEvent::Type EventType) const override;

    // 전달받은 충돌 정보로 파티클과 데칼 생성
    virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

protected:
    // 생명체의 혈액 파티클, 비생명체용 Cue에서는 미지정
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Target")
    TObjectPtr<UNiagaraSystem> TargetBloodSystem = nullptr;

    // 대상 혈액 파티클과 데칼에 적용할 색상
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Target")
    FLinearColor TargetBloodColor = FLinearColor(0.4f, 0.01f, 0.01f, 1.0f);

    // 충돌 대상에 표시할 환경 혈흔 또는 생명체 상처 머티리얼
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal")
    TObjectPtr<UMaterialInterface> DecalMaterial = nullptr;

    // 데칼 투영 크기, X는 투영 깊이이며 Y·Z는 표면 크기
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal")
    FVector DecalSize = FVector(4.0f, 12.0f, 12.0f);

    // 화면 크기 기준 페이드 임계값, 작을수록 먼 거리까지 표시하며 0이면 비활성화
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal", meta = (ClampMin = "0.0", UIMin = "0.0", UIMax = "0.01", ToolTip = "화면에서 데칼이 작아질 때 사라지는 기준. 낮을수록 멀리 표시하며 0이면 화면 크기 페이드를 끕니다. 유지 시간과는 별개입니다."))
    float DecalFadeScreenSize = 0.001f;

    // 생명체의 충돌한 본에 데칼을 부착할지 여부
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal")
    bool bAttachDecalToHitBone = false;

    // 충돌 표면의 바깥쪽으로 연출 위치를 띄울 거리
    UPROPERTY(EditDefaultsOnly, Category = "Impact", meta = (ClampMin = "0.0"))
    float SurfaceOffset = 0.5f;

    // 데칼 생성 후 페이드 시작 전까지 유지할 시간
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal", meta = (ClampMin = "0.0"))
    float DecalHoldTime = 8.0f;

    // 데칼의 페이드가 진행되는 시간
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Decal", meta = (ClampMin = "0.01"))
    float DecalFadeDuration = 1.0f;

    // 피격 위치에서 재생할 3D 효과음, 미지정 시 소리 없음
    // 감쇠·동시 재생 제한·SoundClass는 사운드 에셋에서 지정
    UPROPERTY(EditDefaultsOnly, Category = "Impact|Sound")
    TObjectPtr<USoundBase> ImpactSound = nullptr;

    // 피격 효과음 재생, 파생 Cue에서 공격 방식별 재정의 가능
    virtual void PlayImpactSound(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SoundLocation) const;

    // 공격 방식별 파티클 및 표면 내 회전 확장
    virtual bool SpawnAttackParticle(AActor* MyTarget, const FGameplayCueParameters& Parameters, const FVector& SpawnLocation, const FVector& ImpactNormal) const;
    virtual FRotator GetParticleRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const;
    virtual FRotator GetDecalRotation(const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const;
    virtual void ConfigureParticle(UNiagaraComponent& Particle, const FGameplayCueParameters& Parameters, const FVector& ImpactNormal) const;

    // 파라미터 적용 이후 활성화하는 공통 Niagara 생성
    bool SpawnParticle(AActor* MyTarget, UNiagaraSystem* System, const FVector& SpawnLocation, const FVector& ImpactNormal, const FLinearColor& Color, const FGameplayCueParameters& Parameters) const;
};
