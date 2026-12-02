#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "CityLayoutCoordinator.generated.h"

class UPCGComponent;
class ATBCapturePoint;
class ATBLevelManager;
class UCityNavMeshComponent;
class ULocalFogVolumeComponent;
class UStaticMeshComponent;
class UDecalComponent;
class UMaterialInterface;

USTRUCT(BlueprintType)
// 도시 배치 재현에 필요한 시드와 세대 번호
struct FReplicatedCityLayout
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="City") int32 Seed = 0;
    UPROPERTY(BlueprintReadOnly, Category="City") int32 Revision = 0;
};

USTRUCT()
struct FDestroyedCityProp
{
    GENERATED_BODY()

    UPROPERTY() FName MeshName;
    UPROPERTY() FVector_NetQuantize10 Location;
    UPROPERTY() FVector_NetQuantizeNormal ImpactDirection = FVector::ZeroVector;
    UPROPERTY() double ServerBreakTime = -1.0;
};

USTRUCT()
struct FDestroyedCityProps
{
    GENERATED_BODY()

    UPROPERTY() int32 Revision = 0;
    UPROPERTY() TArray<FDestroyedCityProp> Props;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FCityLayoutReady, int32, Seed, int32, Revision);

// Replicates the layout identity; each machine generates its own non-replicated city.
UCLASS()
class DEVELROCKET_TEAMPROJ_API ACityLayoutCoordinator : public AActor
{
    GENERATED_BODY()
public:
    ACityLayoutCoordinator();

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="City")
    TObjectPtr<AActor> CityVolume;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="City|Navigation")
    TObjectPtr<UCityNavMeshComponent> CityNavMesh;

    UPROPERTY(EditInstanceOnly, Category="City|Fog", meta=(ClampMin="0", ClampMax="32", UIMin="0", UIMax="16"))
    int32 MaxRoadFogVolumes = 8;

    UPROPERTY(EditInstanceOnly, Category="City|Fog", meta=(ClampMin="500", Units="cm"))
    float RoadFogRadius = 1500.0f;

    UPROPERTY(EditInstanceOnly, Category="City|Fog", meta=(ClampMin="0", UIMax="2"))
    float RoadFogDensity = 0.65f;

    UPROPERTY(EditInstanceOnly, Category="City|Blood", meta=(ClampMin="0", UIMax="600"))
    int32 MaxFloorBloodDecals = 320;

    UPROPERTY(EditInstanceOnly, Category="City|Blood", meta=(ClampMin="0", UIMax="400"))
    int32 MaxWallBloodDecals = 180;

    UPROPERTY(ReplicatedUsing=OnRep_Layout, VisibleInstanceOnly, BlueprintReadOnly, Category="City")
    FReplicatedCityLayout Layout;

    // 각 인스턴스의 PCG 생성 완료 알림; NavMesh 준비 완료와는 별개
    UPROPERTY(BlueprintAssignable, Category="City") FCityLayoutReady OnLocalCityReady;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="City") bool bLocalCityReady = false;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="City") void GenerateNewCity();
    static bool IsChargeBreakableProp(const UPrimitiveComponent* Component);
    bool BreakChargePropsAlongPath(const FVector& Start, const FVector& End, const FVector& CapsuleExtent,
        const FVector& ChargeForward);
    bool TryGetBattlefieldNight(bool& bOutIsNight);
    bool TryGetBattlefieldHour(double& OutHour);
    static constexpr double DawnHour = 6.0;
    static constexpr double DuskHour = 20.0;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(Transient) TObjectPtr<UPCGComponent> CityPCG;
    UPROPERTY(Transient) TArray<TObjectPtr<ULocalFogVolumeComponent>> CityFogVolumes;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> CityBloodDecals;
    UPROPERTY() TObjectPtr<UMaterialInterface> CityBloodMaterial;
    UPROPERTY() TArray<TSoftObjectPtr<UMaterialInterface>> FloorBloodSources;
    UPROPERTY() TArray<TSoftObjectPtr<UMaterialInterface>> WallBloodSources;
    UPROPERTY(ReplicatedUsing=OnRep_DestroyedProps) FDestroyedCityProps DestroyedProps;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> ChargePropComponents;
    int32 AppliedDestroyedPropCount = 0;
    int32 GeneratingRevision = 0;
    int32 CompletedRevision = 0;
    double LocalCityReadyServerTime = 0.0;
    bool bInitialized = false;

    UFUNCTION() void OnRep_Layout();
    UFUNCTION() void OnRep_DestroyedProps();
    UFUNCTION() void OnGenerated(UPCGComponent* Component);
    UFUNCTION() void OnCancelled(UPCGComponent* Component);
    UFUNCTION() void OnCleaned(UPCGComponent* Component);
    void ApplyLatestLayout();
    struct FRoadSite
    {
        FVector Location;
        bool bIntersection;
        uint32 PositionHash;
        uint32 Rank = 0;
    };
    void CacheRoadSites();
    TArray<FRoadSite> GetRankedRoadSites(int32 Seed) const;
    TArray<FRoadSite> CachedRoadSites;
    int32 CachedSidewalkBlockCount = 0;
    void BuildRoadFog();
    TArray<FVector> GetCaptureRoadSites(int32 Seed) const;
    void UpdateBattlefieldCapturePoints();
    void SpawnBattlefieldCapturePoints(const ATBLevelManager& Level);
    void ProcessBattlefieldCaptureSpawn();
    void CancelBattlefieldCaptureSpawn();
    void ClearBattlefieldCapturePoints();
    void BuildBoundaryFog();
    void BuildCityBlood();
    void PreloadCityBloodMaterials();
    void RegisterCityBloodDecals();
    void ClearCityBlood();
    TSharedPtr<struct FStreamableHandle> CityBloodMaterialLoad;
    FTimerHandle CityBloodRegistrationTimer;
    int32 NextCityBloodDecal = 0;
    void ClearCityFog();
    void CacheChargePropComponents();
    bool BreakChargeProp(UStaticMeshComponent& Component, int32 InstanceIndex, const FTransform& Transform, const FVector& Direction);

    UPROPERTY() TSubclassOf<ATBCapturePoint> BattlefieldCapturePointClass;
    TArray<TWeakObjectPtr<ATBCapturePoint>> BattlefieldCapturePoints;
    TWeakObjectPtr<AActor> BattlefieldSky;
    TWeakObjectPtr<ATBLevelManager> BattlefieldLevel;
    FTimerHandle BattlefieldCaptureTimer;
    FTimerHandle BattlefieldCaptureSpawnTimer;
    TArray<FVector> PendingCaptureSites;
    TWeakObjectPtr<AActor> CaptureSpawnFloor;
    FBox CaptureSpawnBounds = FBox(ForceInit);
    int32 NextCaptureSite = 0;
    int32 TargetCapturePointCount = 0;
    bool bPlacedCapturePointsThisDay = false;
    int32 CaptureDayIndex = 0;
};
