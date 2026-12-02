#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TBAttackAfterimageComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

// 한 시점의 자세와 투명도를 보관하는 몸 잔상
USTRUCT()
struct FTBAttackAfterimageSnapshot
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> Mesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material = nullptr;

	float Age = 0.0f;
};

// 로컬에서 실제 캐릭터 자세를 복사하고 월드 위치에 남기는 공격 잔상
UCLASS(Transient)
class DEVELROCKET_TEAMPROJ_API UTBAttackAfterimageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTBAttackAfterimageComponent();

	// 원본 메시의 크기·자세를 사용하는 잔상 방출 시작
	UFUNCTION(BlueprintCallable, Category = "Effects|Afterimage")
	bool Start(USkeletalMeshComponent* InSourceMesh, UMaterialInterface* InMaterial, float InEmissionDuration, float InSnapshotLifetime, float InSnapshotInterval, float InOpacity, float InFirstPersonForwardOffset = 0.0f);

	// 새 잔상 생성만 종료하고 이미 생성한 잔상은 자연 소멸
	UFUNCTION(BlueprintCallable, Category = "Effects|Afterimage")
	void StopEmission();

	// 같은 Cue의 중복 시작을 구분할 현재 방출 상태
	UFUNCTION(BlueprintPure, Category = "Effects|Afterimage")
	bool IsEmitting() const { return bEmitting; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 다른 캐릭터와 공유하지 않는 실행별 원본 및 잔상 목록
	TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SnapshotMaterial = nullptr;

	UPROPERTY(Transient)
	TArray<FTBAttackAfterimageSnapshot> Snapshots;

	float EmissionDuration = 0.0f;
	float EmissionAge = 0.0f;
	float SnapshotLifetime = 0.18f;
	float SnapshotInterval = 0.04f;
	float TimeSinceSnapshot = 0.0f;
	float InitialOpacity = 0.15f;
	float FirstPersonForwardOffset = 0.0f;
	FVector LastSnapshotLocation = FVector::ZeroVector;
	bool bEmitting = false;
	bool bHasSnapshotLocation = false;

	// 각 장에 독립 포즈·월드 변환·머티리얼 인스턴스 적용
	bool SpawnSnapshot();

	// 액터 종료·컴포넌트 제거 시 남은 렌더링 컴포넌트 정리
	void ClearSnapshots();
};
