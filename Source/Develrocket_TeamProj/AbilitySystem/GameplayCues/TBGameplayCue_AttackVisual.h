#pragma once

#include "CoreMinimal.h"
#include "GameplayCueNotify_Static.h"
#include "GameplayTagContainer.h"
#include "TBGameplayCue_AttackVisual.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class UMaterialInterface;
class USceneComponent;
class USkeletalMeshComponent;
class UWorld;
class ATBPlayer;

// 검 한 자루의 트레일 양끝 소켓
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackTrailSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail")
	FName StartSocket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail")
	FName EndSocket = NAME_None;
};

// 공격 Cue 태그별 공통 연출 설정
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackVisualSettings
{
	GENERATED_BODY()

	// 실제 호출된 하위 Cue 태그와 정확히 일치하는 설정 선택
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (Categories = "GameplayCue"))
	FGameplayTag CueTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<UNiagaraSystem> NormalSystem = nullptr;

	// TrailSegments가 비어 있을 때 사용하는 기존 부착 소켓
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	FName SocketName = NAME_None;

	// TrailSegments가 비어 있을 때 SocketName과 한 쌍으로 사용하는 끝 소켓
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail")
	FName TrailEndSocketName = NAME_None;

	// 소켓 쌍마다 독립 트레일 재생, 비어 있으면 기존 단일 소켓 설정 사용
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail", meta = (TitleProperty = "StartSocket"))
	TArray<FTBAttackTrailSegment> TrailSegments;

	// 도신 구간을 샘플링할 Niagara Skeletal Mesh 파라미터, 소켓 인덱스 0=시작, 1=끝
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail")
	FName TrailMeshParameterName = TEXT("User.TrailMesh");

	// 기존 Notify에서 사용하던 부착 위치 보정
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	FVector EffectScale = FVector::OneVector;

	// 루프형 시스템도 지정 시간 이후 정리
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "0.01"))
	float EffectDuration = 0.5f;

	// 카메라·검 대신 캐릭터 루트를 따라 이동 흔적 방출
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail")
	bool bAttachToCharacterRoot = false;

	// 방출 종료 후 잔상 유지 상한, 0이면 기존처럼 즉시 정리
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Trail", meta = (ClampMin = "0.0", Units = "s"))
	float TrailFadeOutDuration = 0.0f;

	// 지정 시 Niagara 대신 3인칭 몸의 포즈 잔상 재생
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Afterimage")
	TObjectPtr<UMaterialInterface> AfterimageMaterial = nullptr;

	// 각 포즈 잔상이 사라지는 데 걸리는 시간
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Afterimage", meta = (ClampMin = "0.01", Units = "s"))
	float SnapshotLifetime = 0.16f;

	// 이동 중 포즈 잔상을 남기는 간격
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Afterimage", meta = (ClampMin = "0.01", Units = "s"))
	float SnapshotInterval = 0.04f;

	// 포즈 잔상의 초기 불투명도
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Afterimage", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AfterimageOpacity = 0.14f;

	// 총구와 서버 판정 끝점을 연결할 총격 궤적
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Beam")
	TObjectPtr<UNiagaraSystem> TrailSystem = nullptr;

	// 일반 공격의 총구 발사 이펙트
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Muzzle")
	TObjectPtr<UNiagaraSystem> MuzzleImpactSystem = nullptr;

	// 총구 발사 이펙트의 상대 크기
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Muzzle")
	FVector MuzzleImpactScale = FVector(0.8f);

	// 다른 플레이어 화면의 총구 이펙트 방출 시간
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Muzzle", meta = (ClampMin = "0.001"))
	float MuzzleImpactDuration = 0.10428184f;

	// 본인 1인칭 화면의 총구 이펙트 방출 시간
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Muzzle", meta = (ClampMin = "0.001"))
	float FirstPersonMuzzleImpactDuration = 0.0333333f;

	// 총격 궤적과 발사 이펙트가 공유할 캐릭터 메시의 총구 소켓
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects|Muzzle")
	FName MuzzleSocketName = TEXT("weapon_end");
};

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_AttackVisual : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	// 지연된 WhileActive 중복 재생을 피하는 돌진 시작 이벤트
	virtual bool OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	// 정상 종료·취소 시 해당 캐릭터의 지속형 이펙트 방출 종료
	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

protected:
	// 하나의 Cue BP에서 관리할 공격 태그별 연출 목록
	UPROPERTY(EditDefaultsOnly, Category = "AttackVisuals", meta = (TitleProperty = "CueTag"))
	TArray<FTBAttackVisualSettings> AttackVisuals;

	// 실제 호출 태그에 사용할 실행별 연출 설정 복사
	virtual bool ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const;

private:
	// 시점과 무관하게 3인칭 몸에서 포즈 잔상 생성
	bool SpawnBodyAfterimage(ATBPlayer* Player, const FTBAttackVisualSettings& Settings, FName ActiveCueTag = NAME_None) const;

	// 루트·기존 단일 소켓·여러 도신 구간의 공통 재생 진입점
	bool SpawnAttachedVisual(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag = NAME_None) const;

	// 한 소켓 쌍에 독립 Niagara 컴포넌트와 Skeletal Mesh DI 생성
	bool SpawnAttachedVisualSegment(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const;

	// CDO에 실행 상태를 보관하지 않고 컴포넌트별 방출·잔상 정리
	static void StopAttachedVisual(UNiagaraComponent* Particle, float FadeOutDuration, bool bDetach);

	// 시점별 총구 위치와 고정된 끝점으로 총격 궤적 재생
	bool SpawnBeam(UWorld* World, USkeletalMeshComponent* Mesh, const FVector& TrailEnd, bool bFirstPerson, const FTBAttackVisualSettings& Settings) const;

	// 총구 발사 이펙트 재생 및 시점별 방출 시간 적용
	bool SpawnMuzzle(UWorld* World, USkeletalMeshComponent* Mesh, bool bFirstPerson, const FTBAttackVisualSettings& Settings) const;
};
