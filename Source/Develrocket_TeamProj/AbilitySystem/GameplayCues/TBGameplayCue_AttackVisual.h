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

// 공격별로 편집하고 재생할 연출 종류
UENUM(BlueprintType)
enum class ETBAttackVisualType : uint8
{
	Firearm,
	BladeTrail,
	BodyAfterimage,
	MovementTrail
};

// 검 한 자루의 트레일 양끝 소켓
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackTrailSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	FName StartSocket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	FName EndSocket = NAME_None;
};

// 총의 부착 연출과 검 트레일이 공유하는 위치·크기·방출 종료 설정
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackAttachedVisualSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	TObjectPtr<UNiagaraSystem> NormalSystem = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FName SocketName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FVector LocationOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FRotator RotationOffset = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FVector EffectScale = FVector::OneVector;

	// 메시 소켓 대신 캐릭터 루트에 부착
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	bool bAttachToCharacterRoot = false;

	// 방출 종료 후 정리까지 허용할 시간, 0이면 즉시 정리
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment", meta = (ClampMin = "0.0", Units = "s"))
	float TrailFadeOutDuration = 0.0f;
};

// 총격 궤적·총구 및 총 자체의 부착 연출
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackFirearmSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm")
	FTBAttackAttachedVisualSettings WeaponEffect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm")
	TObjectPtr<UNiagaraSystem> TrailSystem = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm")
	TObjectPtr<UNiagaraSystem> MuzzleImpactSystem = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm")
	FVector MuzzleImpactScale = FVector(0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm", meta = (ClampMin = "0.001", Units = "s"))
	float MuzzleImpactDuration = 0.10428184f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm", meta = (ClampMin = "0.001", Units = "s"))
	float FirstPersonMuzzleImpactDuration = 0.0333333f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Firearm")
	FName MuzzleSocketName = TEXT("weapon_end");
};

// 한 자루 또는 여러 자루의 검 소켓 트레일
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackBladeTrailSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BladeTrail")
	FTBAttackAttachedVisualSettings Attachment;

	// TrailSegments가 비어 있을 때 Attachment.SocketName과 한 쌍으로 사용
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BladeTrail")
	FName TrailEndSocketName = NAME_None;

	// 각 소켓 쌍마다 독립 트레일 생성
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BladeTrail", meta = (TitleProperty = "StartSocket"))
	TArray<FTBAttackTrailSegment> TrailSegments;

	// 소켓 인덱스 0=시작, 1=끝을 전달할 Niagara Skeletal Mesh 파라미터
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BladeTrail")
	FName TrailMeshParameterName = TEXT("User.TrailMesh");
};

// 실제 3인칭 몸의 자세를 복사하는 반투명 잔상
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackBodyAfterimageSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyAfterimage")
	TObjectPtr<UMaterialInterface> Material = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyAfterimage", meta = (ClampMin = "0.01", Units = "s"))
	float SnapshotLifetime = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyAfterimage", meta = (ClampMin = "0.01", Units = "s"))
	float SnapshotInterval = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BodyAfterimage", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Opacity = 0.14f;

	// 개별 Cue에서 전달하는 실행별 1인칭 전방 보정값
	UPROPERTY(Transient)
	float FirstPersonForwardOffset = 0.0f;
};

// 실제 이동 속도에 따라 몸 뒤로 방출하는 비인체형 Niagara 잔류 효과
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackMovementTrailSettings
{
	GENERATED_BODY()

	FTBAttackMovementTrailSettings()
	{
		Attachment.bAttachToCharacterRoot = true;
		Attachment.LocationOffset = FVector(-35.0f, 0.0f, 0.0f);
		Attachment.TrailFadeOutDuration = 0.3f;
	}

	// 캐릭터 루트 기준 위치·크기와 입력 해제 후 소멸 시간
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MovementTrail")
	FTBAttackAttachedVisualSettings Attachment;

	// 이 속도 이하에서는 새 입자 방출 중단
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MovementTrail", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinimumSpeed = 50.0f;

	// 최대 방출량에 도달하는 수평 이동 속도
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MovementTrail", meta = (ClampMin = "1.0", Units = "cm/s"))
	float FullSpeed = 900.0f;

	// 캐릭터별 Cue가 기존 강화 슬롯에서 전달하는 실행별 참조
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> EnhancedSystem = nullptr;
};

// 공격 Cue 태그별 연출 종류와 해당 종류의 설정
USTRUCT(BlueprintType)
struct DEVELROCKET_TEAMPROJ_API FTBAttackVisualSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (Categories = "GameplayCue"))
	FGameplayTag CueTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	ETBAttackVisualType VisualType = ETBAttackVisualType::Firearm;

	// 공격별 방출 시간, 지속형 Cue는 실제 어빌리티 시간 사용
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "0.01", Units = "s"))
	float EffectDuration = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (EditCondition = "VisualType == ETBAttackVisualType::Firearm", EditConditionHides))
	FTBAttackFirearmSettings Firearm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (EditCondition = "VisualType == ETBAttackVisualType::BladeTrail", EditConditionHides))
	FTBAttackBladeTrailSettings BladeTrail;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (EditCondition = "VisualType == ETBAttackVisualType::BodyAfterimage", EditConditionHides))
	FTBAttackBodyAfterimageSettings BodyAfterimage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (EditCondition = "VisualType == ETBAttackVisualType::MovementTrail", EditConditionHides))
	FTBAttackMovementTrailSettings MovementTrail;

	// 선택한 종류의 부착 설정, 몸 잔상은 부착 설정을 사용하지 않음
	FTBAttackAttachedVisualSettings* GetAttachmentSettings();
	const FTBAttackAttachedVisualSettings* GetAttachmentSettings() const;

	// 기본 프로퍼티 직렬화를 유지하면서 설정 버전 기록
	bool Serialize(FArchive& Ar);

	// 기존 BP의 평면 설정을 종류별 그룹으로 한 번만 이전
	void PostSerialize(const FArchive& Ar);
	static bool ShouldMigrateLegacySettings(const FArchive& Ar);

private:
	// 기존 에셋 로드 전용 필드, 편집·새 저장에는 사용하지 않음
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> NormalSystem_DEPRECATED = nullptr;
	UPROPERTY()
	FName SocketName_DEPRECATED = NAME_None;
	UPROPERTY()
	FName TrailEndSocketName_DEPRECATED = NAME_None;
	UPROPERTY()
	TArray<FTBAttackTrailSegment> TrailSegments_DEPRECATED;
	UPROPERTY()
	FName TrailMeshParameterName_DEPRECATED = TEXT("User.TrailMesh");
	UPROPERTY()
	FVector LocationOffset_DEPRECATED = FVector::ZeroVector;
	UPROPERTY()
	FRotator RotationOffset_DEPRECATED = FRotator::ZeroRotator;
	UPROPERTY()
	FVector EffectScale_DEPRECATED = FVector::OneVector;
	UPROPERTY()
	bool bAttachToCharacterRoot_DEPRECATED = false;
	UPROPERTY()
	float TrailFadeOutDuration_DEPRECATED = 0.0f;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> AfterimageMaterial_DEPRECATED = nullptr;
	UPROPERTY()
	float SnapshotLifetime_DEPRECATED = 0.16f;
	UPROPERTY()
	float SnapshotInterval_DEPRECATED = 0.04f;
	UPROPERTY()
	float AfterimageOpacity_DEPRECATED = 0.14f;
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> TrailSystem_DEPRECATED = nullptr;
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> MuzzleImpactSystem_DEPRECATED = nullptr;
	UPROPERTY()
	FVector MuzzleImpactScale_DEPRECATED = FVector(0.8f);
	UPROPERTY()
	float MuzzleImpactDuration_DEPRECATED = 0.10428184f;
	UPROPERTY()
	float FirstPersonMuzzleImpactDuration_DEPRECATED = 0.0333333f;
	UPROPERTY()
	FName MuzzleSocketName_DEPRECATED = TEXT("weapon_end");
};

template<>
struct TStructOpsTypeTraits<FTBAttackVisualSettings> : public TStructOpsTypeTraitsBase2<FTBAttackVisualSettings>
{
	enum { WithSerializer = true, WithPostSerialize = true };
};

UCLASS(Blueprintable)
class DEVELROCKET_TEAMPROJ_API UTBGameplayCue_AttackVisual : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	// 지연된 WhileActive 중복 재생을 피하는 돌진 시작 이벤트
	virtual bool OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	// 이미 유지 중인 이동 효과의 지연 수신·재관련성 진입 처리
	virtual bool WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

	// 정상 종료·취소 시 해당 캐릭터의 지속형 이펙트 방출 종료
	virtual bool OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;

protected:
	// 하나의 Cue BP에서 관리할 공격 태그별 연출 목록
	UPROPERTY(EditDefaultsOnly, Category = "AttackVisuals", meta = (TitleProperty = "CueTag"))
	TArray<FTBAttackVisualSettings> AttackVisuals;

	// 실제 호출 태그에 사용할 실행별 연출 설정 복사
	virtual bool ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const;

private:
	// Cue별 로컬 컴포넌트에서 지속 이동 효과와 강화 색상 전환 관리
	bool SpawnMovementTrail(ATBPlayer* Player, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const;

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
