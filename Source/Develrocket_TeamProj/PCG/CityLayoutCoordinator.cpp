#include "PCG/CityLayoutCoordinator.h"
#include "PCG/CityNavMeshComponent.h"

#include "Framework/TBCapturePoint.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PCGComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogCityLayout, Log, All);

namespace
{
    constexpr TCHAR BattlefieldCapturePointPath[] =
        TEXT("/Game/_Game/Blueprints/PCG/PCGData/BP_CapturePoint.BP_CapturePoint_C");
}

ACityLayoutCoordinator::ACityLayoutCoordinator()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = false;
    CityNavMesh = CreateDefaultSubobject<UCityNavMeshComponent>(TEXT("CityNavMesh"));
    static const ConstructorHelpers::FClassFinder<AActor> PointClass(BattlefieldCapturePointPath);
    BattlefieldCapturePointClass = PointClass.Class.Get();
    static const ConstructorHelpers::FObjectFinder<UMaterialInterface> BloodMaterial(
        TEXT("/Game/_Assets/Particles/City/M_CityBloodDecal.M_CityBloodDecal"));
    CityBloodMaterial = BloodMaterial.Object;
    const auto AddBloodSources = [](TArray<TSoftObjectPtr<UMaterialInterface>>& Sources,
        const TCHAR* Folder, const TCHAR* Prefix, int32 Count)
    {
        for (int32 Index = 1; Index <= Count; ++Index)
        {
            const FString Name = FString::Printf(TEXT("%s_%02d"), Prefix, Index);
            Sources.Emplace(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), Folder, *Name, *Name)));
        }
    };
    AddBloodSources(FloorBloodSources, TEXT("/Game/_Assets/_Original/RealisticBlood/_Commons/Materials/Decals"), TEXT("MI_BloodDecal"), 11);
    AddBloodSources(FloorBloodSources, TEXT("/Game/_Assets/_Original/RealisticBlood/_Commons/Materials/Decals/Puddles"), TEXT("MI_BloodPuddle"), 4);
    AddBloodSources(WallBloodSources, TEXT("/Game/_Assets/_Original/RealisticBlood/_Commons/Materials/Decals/Splatter"), TEXT("MI_BloodSplatterDecal"), 6);
}

void ACityLayoutCoordinator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACityLayoutCoordinator, Layout);
    DOREPLIFETIME(ACityLayoutCoordinator, DestroyedProps);
}

void ACityLayoutCoordinator::BeginPlay()
{
    Super::BeginPlay();
    CityPCG = CityVolume ? CityVolume->FindComponentByClass<UPCGComponent>() : nullptr;
    if (!CityPCG)
    {
        UE_LOG(LogCityLayout, Error, TEXT("CityVolume or its PCG component is missing on %s"), *GetName());
        return;
    }
    CityPCG->OnPCGGraphGeneratedExternal.AddDynamic(this, &ACityLayoutCoordinator::OnGenerated);
    CityPCG->OnPCGGraphCancelledExternal.AddDynamic(this, &ACityLayoutCoordinator::OnCancelled);
    CityPCG->OnPCGGraphCleanedExternal.AddDynamic(this, &ACityLayoutCoordinator::OnCleaned);
    // 복제된 배치 상태가 도착한 뒤 명시적으로 PCG 생성
    CityPCG->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;
    CityPCG->CleanupLocalImmediate(true);
    bInitialized = true;
    PreloadCityBloodMaterials();
    if (HasAuthority())
    {
        GenerateNewCity();
        if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("L_Battlefield"))
        {
            if (!BattlefieldCapturePointClass)
            {
                BattlefieldCapturePointClass = LoadClass<ATBCapturePoint>(nullptr, BattlefieldCapturePointPath);
            }
            if (BattlefieldCapturePointClass)
            {
                GetWorldTimerManager().SetTimer(BattlefieldCaptureTimer, this, &ThisClass::UpdateBattlefieldCapturePoints, 0.2f, true);
            }
        }
    }
    else ApplyLatestLayout();
}

void ACityLayoutCoordinator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bInitialized = false;
    GetWorldTimerManager().ClearTimer(BattlefieldCaptureTimer);
    CancelBattlefieldCaptureSpawn();
    CityBloodMaterialLoad.Reset();
    ClearCityFog();
    ClearCityBlood();
    if (CityPCG)
    {
        CityPCG->OnPCGGraphGeneratedExternal.RemoveDynamic(this, &ACityLayoutCoordinator::OnGenerated);
        CityPCG->OnPCGGraphCancelledExternal.RemoveDynamic(this, &ACityLayoutCoordinator::OnCancelled);
        CityPCG->OnPCGGraphCleanedExternal.RemoveDynamic(this, &ACityLayoutCoordinator::OnCleaned);
    }
    Super::EndPlay(EndPlayReason);
}

void ACityLayoutCoordinator::GenerateNewCity()
{
    if (!HasAuthority() || !bInitialized) return;
    Layout.Seed = static_cast<int32>(GetTypeHash(FGuid::NewGuid()) & 0x7fffffff);
    ++Layout.Revision;
    DestroyedProps.Revision = Layout.Revision;
    DestroyedProps.Props.Reset();
    ForceNetUpdate();
    ApplyLatestLayout();
}

void ACityLayoutCoordinator::OnRep_Layout()
{
    ApplyLatestLayout();
}

void ACityLayoutCoordinator::ApplyLatestLayout()
{
    if (!bInitialized || !CityPCG || Layout.Revision <= 0 || CompletedRevision == Layout.Revision) return;
    bLocalCityReady = false;
    if (HasAuthority()) ClearBattlefieldCapturePoints();
    if (HasAuthority() && CityNavMesh) CityNavMesh->InvalidateCityNavigation();
    // 진행 중인 이전 생성이 끝나면 완료 콜백에서 최신 세대 재적용
    if (CityPCG->IsGenerating() || CityPCG->IsCleaningUp()) return;
    ClearCityFog();
    ClearCityBlood();
    CityPCG->CleanupLocalImmediate(true);
    CityPCG->Seed = Layout.Seed;
    GeneratingRevision = Layout.Revision;
    UE_LOG(LogCityLayout, Display, TEXT("Generating world=%s role=%d seed=%d revision=%d"),
        *GetWorld()->GetName(), static_cast<int32>(GetLocalRole()), Layout.Seed, Layout.Revision);
    CityPCG->GenerateLocal(true);
}

void ACityLayoutCoordinator::OnGenerated(UPCGComponent* Component)
{
    if (Component != CityPCG || !bInitialized) return;
    if (GeneratingRevision != Layout.Revision)
    {
        // 생성 도중 새 시드가 도착한 경우 이전 결과 대신 최신 배치 요청
        GetWorldTimerManager().SetTimerForNextTick(this, &ACityLayoutCoordinator::ApplyLatestLayout);
        return;
    }
    CompletedRevision = GeneratingRevision;
    CacheRoadSites();
    BuildRoadFog();
    BuildBoundaryFog();
    AppliedDestroyedPropCount = 0;
    CacheChargePropComponents();
    if (!CityBloodMaterialLoad || CityBloodMaterialLoad->HasLoadCompleted()) BuildCityBlood();
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    LocalCityReadyServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    bLocalCityReady = true;
    OnRep_DestroyedProps();
    UE_LOG(LogCityLayout, Display, TEXT("Ready world=%s role=%d seed=%d revision=%d"),
        *GetWorld()->GetName(), static_cast<int32>(GetLocalRole()), Layout.Seed, Layout.Revision);
    // 서버에서 도시 생성 완료 후 NavMesh 갱신 요청
    if (HasAuthority() && CityNavMesh) CityNavMesh->RequestCityNavigationUpdate(CityVolume, Layout.Revision);
    OnLocalCityReady.Broadcast(Layout.Seed, Layout.Revision);
}

void ACityLayoutCoordinator::OnCleaned(UPCGComponent* Component)
{
    if (Component == CityPCG)
    {
        CachedRoadSites.Reset();
        CachedSidewalkBlockCount = 0;
        ClearCityFog();
        ClearCityBlood();
    }
}

void ACityLayoutCoordinator::OnCancelled(UPCGComponent* Component)
{
    if (Component == CityPCG && bInitialized && CompletedRevision != Layout.Revision)
        GetWorldTimerManager().SetTimerForNextTick(this, &ACityLayoutCoordinator::ApplyLatestLayout);
}
