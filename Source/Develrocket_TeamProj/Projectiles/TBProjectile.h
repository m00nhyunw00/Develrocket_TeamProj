#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "Combat/TBHeadshotSettings.h"
#include "TBProjectile.generated.h"

class ATBCharacterBase;
class UAudioComponent;
class USoundBase;
class UAbilitySystemComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UGameplayEffect;
class UTBProjectileMovementComponent;

// 충돌 결과 전달
DECLARE_MULTICAST_DELEGATE_OneParam(FTBProjectileHit, const FHitResult&);

// 투사체 종료 및 실제 발사 여부 전달
DECLARE_MULTICAST_DELEGATE_OneParam(FTBProjectileFinished, bool);

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API ATBProjectile : public AActor
{
    GENERATED_BODY()

public:
    ATBProjectile();

    FTBProjectileHit OnHit;
    FTBProjectileFinished OnFinished;

    // 발사 전 공격 정보 초기화
    bool InitializeAttackDamage(ATBCharacterBase* InAttacker, float InDamage, const TArray<TSubclassOf<AActor>>& InAllowedTargetClasses, bool bInRequireUnblockedAttacker, bool bInUseSlashImpact = false, const FTBHeadshotSettings& InHeadshotSettings = FTBHeadshotSettings());

    // 서버에서 투사체 발사
    virtual bool Launch();

    // 발사 전 미리보기, 0·0 지름은 기존 외형 크기 유지
    bool InitializeChargePreview(float StartServerTime, float FullChargeSeconds, float MinDiameter, float MaxDiameter);

    // 원본 BP 크기에 곱하는 발사 배율과 월드 지름 설정
    bool SetFlightScale(float UniformScale);
    bool SetFlightDiameter(float Diameter);

    // 실제 피해 성공 직후 적용할 서버 스턴 정보
    bool SetStunPayload(float StunSeconds, TSubclassOf<UGameplayEffect> StunEffect);

    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // 발사 시작 여부 조회
    bool HasLaunched() const
    {
        return bLaunched;
    }

protected:
    // 외형과 충돌 판정을 함께 담당하는 루트 메시
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
    TObjectPtr<UStaticMeshComponent> ProjectileMesh;

    // 서버 투사체 이동
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
    TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

    // 분리 모드의 소멸 판정 루트, 별도 메시 미지정 시 원본 메시 축소 사용
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile|Collision")
    TObjectPtr<UStaticMeshComponent> CoreCollision;

    // 원본 메시의 외곽 피해 판정과 작은 중심 소멸 판정 분리
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Collision")
    bool bUseSeparateDamageCollision = false;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Collision", meta = (ClampMin = "0.01", ClampMax = "1.0"))
    float CoreCollisionScale = 0.7f;

    // 단일·분리 충돌 공통 Pawn 관통 여부, 환경 차단은 유지
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
    bool bPiercing = false;

    // 참격 투사체의 상처 방향을 결정할 메시 로컬 축
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Impact")
    FVector SlashLocalDirection = FVector::UpVector;

    // 서버 투사체 수명
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.1"))
    float LifeSeconds = 5.0f;

    // 발사 후 날아가는 동안 붙어서 도는 루프 (충전 미리보기 중에는 재생 안 함)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Sound")
    TObjectPtr<USoundBase> FlightLoopSound;

    // 투사체가 사라지는 위치에서 한 번 재생 (명중·벽 충돌·수명 종료 공통)
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Sound")
    TObjectPtr<USoundBase> ImpactSound;

    virtual void BeginPlay() override;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // 차단 충돌 처리
    UFUNCTION()
    virtual void HandleCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& HitResult);

    // 관통 대상과의 겹침 처리
    UFUNCTION()
    virtual void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

private:
    friend class UTBProjectileMovementComponent;

    // 저장된 공격 정보로 명중 피해 적용
    bool ApplyHitDamage(const FHitResult& HitResult);

    // 이동 서브스텝마다 외곽 후보와 중심 차단 시점 비교
    bool ResolveSeparatedSweep(const FVector& Delta, const FQuat& NewRotation, FHitResult* OutHit);
    bool IsDamageOccluded(const FHitResult& Hit, const FVector& CenterAtHit) const;
    void ResolveImpact(const FHitResult& HitResult, bool bDamageAlreadyApplied);
    void ConfigureCollisionLayout();
    UStaticMeshComponent* GetMovementCollision() const;
    void UpdateChargeVisual();
    void ApplyVisualState();

    UFUNCTION()
    void OnRep_VisualState();

    // 복제된 발사 크기와 충전 시간으로 각 화면에서 동일한 외형 표시
    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float FlightScale = 1.0f;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    bool bChargePreview = false;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float ChargeStartServerTime = 0.0f;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float ChargeFullSeconds = 1.0f;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float ChargeMinDiameter = 0.0f;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float ChargeMaxDiameter = 0.0f;

    UPROPERTY(Transient)
    TSubclassOf<UGameplayEffect> HitStunEffect;

    float HitStunSeconds = 0.0f;
    float PendingFlightDiameter = 0.0f;
    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    FVector OriginalRootScale = FVector::OneVector;

    UPROPERTY(ReplicatedUsing = OnRep_VisualState)
    float OriginalVisualDiameter = 0.0f;

    // 재생 중인 비행 루프
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> FlightAudio;
    bool bCollisionLayoutConfigured = false;

    // 발사 당시 공격자와 ASC
    TWeakObjectPtr<ATBCharacterBase> DamageSource;
    TWeakObjectPtr<UAbilitySystemComponent> DamageSourceASC;

    // 발사 시 확정한 피해량
    float DamageAtLaunch = 0.0f;

    // 어빌리티 종료 후에도 유지할 발사 당시 헤드샷 설정
    UPROPERTY(Transient)
    FTBHeadshotSettings HeadshotSettingsAtLaunch;

    // 명중 시 공격자의 행동 가능 상태 검사 여부
    bool bRequireUnblockedDamageSource = false;

    // 발사 어빌리티에서 선택한 검격 피격 연출 사용 여부
    bool bUseSlashImpact = false;

    // 피해를 허용하는 대상 클래스
    UPROPERTY(Transient)
    TArray<TSubclassOf<AActor>> DamageTargetClasses;

    // 이번 투사체로 피해를 적용한 대상
    TSet<TWeakObjectPtr<AActor>> DamagedActors;

    // 종료 시 발사자 측 이동 제외 설정 복구
    TWeakObjectPtr<UPrimitiveComponent> IgnoredSourceRoot;

    // 발사 시작 여부
    bool bLaunched = false;

    // 차단 충돌 처리 완료 여부
    bool bResolved = false;
};
