#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TBMeleeTraceComponent.generated.h"

class UPrimitiveComponent;

// 하나의 소켓 구간에 대한 판정 설정
USTRUCT(BlueprintType)
struct FTBMeleeTraceSegment
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee")
    FName StartSocket = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee")
    FName EndSocket = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0.1"))
    float Radius = 12.0f;
};

// 실제 명중한 소켓 구간과 접촉 지점의 이동 방향
struct FTBMeleeHitData
{
    FHitResult HitResult;
    FVector SlashDirection = FVector::ZeroVector;
    int32 SegmentIndex = INDEX_NONE;
};

// 기존 판정 소비자와 방향 정보를 사용하는 공격의 독립 통지
DECLARE_MULTICAST_DELEGATE_OneParam(FTBMeleeTraceHit, const FHitResult&);
DECLARE_MULTICAST_DELEGATE_OneParam(FTBMeleeTraceImpact, const FTBMeleeHitData&);

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class DEVELROCKET_TEAMPROJ_API UTBMeleeTraceComponent  : public UActorComponent
{
    GENERATED_BODY()

public:
    UTBMeleeTraceComponent();

    FTBMeleeTraceHit OnHit;
    FTBMeleeTraceImpact OnImpact;

    // 검 위의 동일한 접촉 위치가 포즈 사이에서 이동한 방향 계산
    static FVector CalculateSlashDirection(const FVector& ImpactPoint, const FVector& PreviousStart, const FVector& PreviousEnd, const FVector& CurrentStart, const FVector& CurrentEnd);

    // 검사 메시 지정 및 공격 준비
    bool PrepareAttack(UPrimitiveComponent* InMesh, float InBladeReachExtension = 0.0f);
    void SetTraceRadiusScale(float Scale);

    // 애니메이션의 타격 구간 제어
    void StartTrace();
    void StopTrace();

    // 공격 종료 시 전체 상태 정리
    void FinishAttack();

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    
protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // 캐릭터별 소켓 이름과 개수 설정
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Melee")
    TArray<FTBMeleeTraceSegment> TraceSegments;

    // 한 타격 구간에서 연속된 검사 위치 사이의 목표 간격(cm)
    UPROPERTY(EditDefaultsOnly, Category = "Combat|Melee", meta = (ClampMin = "0.1", Units = "cm"))
    float MaxTraceStepDistance = 10.0f;

    UPROPERTY(EditDefaultsOnly, Category = "Combat|Melee")
    TEnumAsByte<EDrawDebugTrace::Type> DrawDebugType = EDrawDebugTrace::None;

private:
    struct FSegmentPose
    {
        FVector Start;
        FVector End;
    };

    void TraceCurrentPose();
    bool SweepSegment(AActor* OwnerActor, const FSegmentPose& Previous, const FSegmentPose& Current, int32 SegmentIndex, float Radius,
        const TArray<AActor*>& IgnoredActors, TArray<FHitResult>& Hits, uint32 CurrentRevision);

    TWeakObjectPtr<UPrimitiveComponent> TraceMesh;
    TArray<FSegmentPose> PreviousPoses;

    // 현재 판정 구간에서 이미 감지한 대상
    TSet<TWeakObjectPtr<AActor>> HitActors;

    bool bAttackPrepared = false;
    bool bTracing = false;
    float TraceRadiusScale = 1.0f;
    float BladeReachExtension = 0.0f;

    // 타격 콜백 도중 판정 상태 변경 확인
    uint32 TraceRevision = 0;
};
