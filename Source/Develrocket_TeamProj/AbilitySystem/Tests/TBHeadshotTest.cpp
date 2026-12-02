#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/TBGameplayAbility_Hitscan.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Melee.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Projectile.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Player/TBCrow.h"
#include "Combat/TBHeadshotSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Projectiles/TBProjectile.h"
#include "UObject/UnrealType.h"
#include <limits>

namespace TBHeadshotTest
{
    const TArray<FName>* GetHeadshotBones(const ATBPlayer* Player)
    {
        const FArrayProperty* Property = Player ? FindFProperty<FArrayProperty>(Player->GetClass(), TEXT("HeadshotBoneNames")) : nullptr;
        return Property && CastField<FNameProperty>(Property->Inner) ? Property->ContainerPtrToValuePtr<TArray<FName>>(Player) : nullptr;
    }

    FString DescribeHeadshotAsset(const ATBPlayer* Player)
    {
        if (!Player) return TEXT("Headshot asset: player class failed to load");
        const USkeletalMeshComponent* Mesh = Player->GetMesh();
        const UPhysicsAsset* PhysicsAsset = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
        TArray<FString> BodyBones;
        if (PhysicsAsset)
        {
            for (const USkeletalBodySetup* Setup : PhysicsAsset->SkeletalBodySetups)
            {
                BodyBones.Add(Setup ? Setup->BoneName.ToString() : TEXT("<null>"));
            }
        }
        TArray<FString> ConfiguredBones;
        if (const TArray<FName>* Bones = GetHeadshotBones(Player))
        {
            for (const FName& Bone : *Bones) ConfiguredBones.Add(Bone.ToString());
        }
        const bool bDefaultHeadValid = Mesh && PhysicsAsset && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE
            && PhysicsAsset->FindBodyIndex(TEXT("head")) != INDEX_NONE;
        return FString::Printf(TEXT("Headshot asset: Player=%s Mesh=%s PhysicsAsset=%s ConfiguredBones=[%s] DefaultHeadValid=%d BodyBones=[%s]"),
            *GetNameSafe(Player), *GetPathNameSafe(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr), *GetPathNameSafe(PhysicsAsset),
            *FString::Join(ConfiguredBones, TEXT(", ")), bDefaultHeadValid, *FString::Join(BodyBones, TEXT(", ")));
    }

    // 실제 플레이어·Physics Asset·피해 GE를 사용하는 격리 서버 월드
    struct FTestWorld
    {
        UWorld* World = nullptr;
        UClass* PlayerClass = nullptr;
        UClass* StateClass = nullptr;
        UTBCharacterClassData* ClassData = nullptr;
        TArray<TWeakObjectPtr<UTBAbilitySystemComponent>> AbilitySystems;
        TArray<TWeakObjectPtr<ATBCrow>> Players;

        ~FTestWorld()
        {
            for (const TWeakObjectPtr<UTBAbilitySystemComponent>& ASC : AbilitySystems)
            {
                if (ASC.IsValid()) ASC->CancelAllAbilities();
            }
            if (World)
            {
                World->EndPlay(EEndPlayReason::Quit);
                GEngine->DestroyWorldContext(World);
                World->DestroyWorld(false);
            }
        }

        bool Initialize()
        {
            PlayerClass = LoadClass<ATBCrow>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_Crow.BP_Crow_C"));
            StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_TBPlayerState_Crow.BP_TBPlayerState_Crow_C"));
            ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Crow.DA_Crow"));
            if (!PlayerClass || !StateClass || !ClassData) return false;
            World = UWorld::CreateWorld(EWorldType::Game, false);
            if (!World) return false;
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
            World->InitializeActorsForPlay(FURL());
            UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();
            return World->AreActorsInitialized();
        }

        ATBCrow* SpawnPlayer(const FVector& Location, UTBAbilitySystemComponent*& OutASC)
        {
            FActorSpawnParameters Spawn;
            Spawn.ObjectFlags |= RF_Transient;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            ATBCrow* Player = World->SpawnActor<ATBCrow>(PlayerClass, Location, FRotator::ZeroRotator, Spawn);
            ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
            AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
            FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
            if (!Player || !State || !Controller || !ASCProperty) return nullptr;
            Controller->Possess(Player);
            State->SetOwner(Controller);
            Player->SetPlayerState(State);
            OutASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
            if (!OutASC) return nullptr;
            AbilitySystems.Add(OutASC);
            Players.Add(Player);
            ASCProperty->SetObjectPropertyValue_InContainer(Player, OutASC);
            OutASC->InitAbilityActorInfo(State, Player);
            Player->GetMesh()->InitAnim(true);
            Player->GetFirstPersonMesh()->InitAnim(true);
            Player->GetMesh()->RefreshBoneTransforms();
            State->SetSelectedClassData(ClassData);
            State->InitializeGameplayData();
            OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 1000.0f);
            OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1000.0f);
            Player->OnRep_PlayerState();
            return State->IsGameplayDataInitialized() ? Player : nullptr;
        }

        void BeginPlay()
        {
            World->SetBegunPlay(true);
            for (const TWeakObjectPtr<ATBCrow>& Player : Players)
            {
                if (Player.IsValid() && !Player->HasActorBegunPlay()) Player->DispatchBeginPlay();
            }
        }

        // 다른 부위의 차단을 유지하며 노출된 머리 바디를 찾는 실제 히트스캔
        bool TraceHead(ATBCrow* Player, FHitResult& OutHit, FAutomationTestBase& Test) const
        {
            USkeletalMeshComponent* Mesh = Player->GetMesh();
            UPhysicsAsset* PhysicsAsset = Mesh->GetPhysicsAsset();
            const TArray<FName>* HeadBones = GetHeadshotBones(Player);
            TArray<FString> Diagnostics;
            Diagnostics.Add(DescribeHeadshotAsset(Player));
            Diagnostics.Add(FString::Printf(TEXT("Head trace state: Registered=%d PhysicsState=%d Collision=%d ObjectType=%d HitscanResponse=%d MeshTransform=%s"),
                Mesh->IsRegistered(), Mesh->IsPhysicsStateCreated(), static_cast<int32>(Mesh->GetCollisionEnabled()),
                static_cast<int32>(Mesh->GetCollisionObjectType()), static_cast<int32>(Mesh->GetCollisionResponseToChannel(ECC_GameTraceChannel2)),
                *Mesh->GetComponentTransform().ToString()));
            TMap<FName, int32> HitBoneCounts;
            if (PhysicsAsset && HeadBones)
            {
                // 피격 BP에서 지정한 바디만 후보로 사용
                for (const FName& HeadBone : *HeadBones)
                {
                    const int32 BodyIndex = PhysicsAsset->FindBodyIndex(HeadBone);
                    const int32 BoneIndex = Mesh->GetBoneIndex(HeadBone);
                    Diagnostics.Add(FString::Printf(TEXT("Head candidate: Bone=%s BoneIndex=%d BodyIndex=%d"), *HeadBone.ToString(), BoneIndex, BodyIndex));
                    if (BodyIndex == INDEX_NONE || BoneIndex == INDEX_NONE) continue;
                    const USkeletalBodySetup* Body = PhysicsAsset->SkeletalBodySetups[BodyIndex];
                    if (!Body) continue;
                    const FTransform BoneTransform = Mesh->GetBoneTransform(BoneIndex);
                    const FBox BodyBounds = Body->AggGeom.CalcAABB(BoneTransform);
                    const FVector Center = BodyBounds.GetCenter();
                    FBodyInstance* BodyInstance = Mesh->GetBodyInstance(HeadBone);
                    Diagnostics.Add(FString::Printf(TEXT("Head body: Shapes=%d BoundsValid=%d Center=%s Extent=%s BoneTransform=%s BodyInstanceValid=%d BodyTransform=%s DefaultCollision=%d RuntimeCollision=%d"),
                        Body->AggGeom.GetElementCount(), BodyBounds.IsValid, *Center.ToString(), *BodyBounds.GetExtent().ToString(), *BoneTransform.ToString(),
                        BodyInstance && BodyInstance->IsValidBodyInstance(), BodyInstance ? *BodyInstance->GetUnrealWorldTransform().ToString() : TEXT("<none>"),
                        static_cast<int32>(Body->DefaultInstance.GetCollisionEnabled()), BodyInstance ? static_cast<int32>(BodyInstance->GetCollisionEnabled()) : -1));
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(TBHeadshotPhysicsTest), false);
                    const double Distance = FMath::Max(200.0, Mesh->Bounds.SphereRadius * 2.0);
                    const FVector Extent = BodyBounds.GetExtent();
                    const FVector Samples[] = { Center, Center + FVector(Extent.X * 0.5, 0.0, 0.0), Center - FVector(Extent.X * 0.5, 0.0, 0.0),
                        Center + FVector(0.0, Extent.Y * 0.5, 0.0), Center - FVector(0.0, Extent.Y * 0.5, 0.0),
                        Center + FVector(0.0, 0.0, Extent.Z * 0.5), Center - FVector(0.0, 0.0, Extent.Z * 0.5) };
                    for (const FVector& Sample : Samples)
                    {
                        for (int32 X = -1; X <= 1; ++X)
                        for (int32 Y = -1; Y <= 1; ++Y)
                        for (int32 Z = -1; Z <= 1; ++Z)
                        {
                            const FVector Direction = FVector(X, Y, Z).GetSafeNormal();
                            if (Direction.IsNearlyZero()) continue;
                            const FVector Start = Sample - Direction * Distance;
                            const FVector End = Sample + Direction * Distance;
                            const bool bHit = World->LineTraceSingleByChannel(OutHit, Start, End, ECC_GameTraceChannel2, Query);
                            ++HitBoneCounts.FindOrAdd(bHit ? OutHit.BoneName : NAME_None);
                            if (bHit && Player->IsHeadshotHit(OutHit)) return true;
                        }
                    }
                    FHitResult DirectBodyHit;
                    const bool bBodyTraceHit = BodyInstance && BodyInstance->LineTrace(DirectBodyHit,
                        Center - FVector::ForwardVector * Distance, Center + FVector::ForwardVector * Distance, false);
                    Diagnostics.Add(FString::Printf(TEXT("Head body diagnostic only: GeometricHit=%d Bone=%s Point=%s"),
                        bBodyTraceHit, *DirectBodyHit.BoneName.ToString(), *DirectBodyHit.ImpactPoint.ToString()));
                }
            }
            TArray<FString> HitSummary;
            for (const TPair<FName, int32>& Entry : HitBoneCounts)
            {
                HitSummary.Add(FString::Printf(TEXT("%s=%d"), *Entry.Key.ToString(), Entry.Value));
            }
            Diagnostics.Add(FString::Printf(TEXT("Head trace first-hit counts (None includes misses): %s"), *FString::Join(HitSummary, TEXT(", "))));
            for (const FString& Diagnostic : Diagnostics) Test.AddInfo(Diagnostic);
            return false;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHeadshotRulesTest, "Develrocket.Combat.Headshot.RulesAndPhysics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBHeadshotRulesTest::RunTest(const FString& Parameters)
{
    const TCHAR* OtherPlayerAssets[] = {
        TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_Blackwood.BP_Blackwood_C"),
        TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_Amanai.BP_Amanai_C")
    };
    for (const TCHAR* Asset : OtherPlayerAssets)
    {
        const UClass* PlayerClass = LoadClass<ATBPlayer>(nullptr, Asset);
        const ATBPlayer* Player = PlayerClass ? PlayerClass->GetDefaultObject<ATBPlayer>() : nullptr;
        if (!TestNotNull(FString::Printf(TEXT("Player headshot configuration loads: %s"), Asset), Player)) return false;
        const USkeletalMeshComponent* Mesh = Player->GetMesh();
        const UPhysicsAsset* PhysicsAsset = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
        const TArray<FName>* Bones = TBHeadshotTest::GetHeadshotBones(Player);
        bool bValidBones = PhysicsAsset && Bones && !Bones->IsEmpty();
        if (bValidBones)
        {
            for (const FName& Bone : *Bones)
            {
                bValidBones &= !Bone.IsNone() && Mesh->GetBoneIndex(Bone) != INDEX_NONE && PhysicsAsset->FindBodyIndex(Bone) != INDEX_NONE;
            }
        }
        if (!TestTrue(FString::Printf(TEXT("Configured headshot bones exist on the mesh and Physics Asset: %s"), Asset), bValidBones))
        {
            AddInfo(TBHeadshotTest::DescribeHeadshotAsset(Player));
            return false;
        }
    }
    TBHeadshotTest::FTestWorld Fixture;
    if (!TestTrue(TEXT("Actual player assets and isolated world initialize"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* ASC = nullptr;
    ATBCrow* Player = Fixture.SpawnPlayer(FVector(0.0, 0.0, 100.0), ASC);
    if (!TestTrue(TEXT("Headshot target initializes"), Player && ASC)) return false;
    Fixture.BeginPlay();
    FHitResult HeadHit;
    if (!TestTrue(TEXT("Simple collision hits the actual head Physics Asset body"), Fixture.TraceHead(Player, HeadHit, *this))) return false;
    TestTrue(TEXT("Actual head body is accepted by the target"), Player->IsHeadshotHit(HeadHit));
    FHitResult HitscanHit;
    TestTrue(TEXT("Hitscan channel reaches the head mesh through the capsule"),
        Fixture.World->LineTraceSingleByChannel(HitscanHit, HeadHit.TraceStart, HeadHit.TraceEnd, ECC_GameTraceChannel2)
        && HitscanHit.GetComponent() == Player->GetMesh() && HitscanHit.BoneName == HeadHit.BoneName);

    FTBHeadshotSettings Settings;
    TestFalse(TEXT("Headshots default to disabled"), Settings.bCanHeadshot);
    TestEqual(TEXT("Default multiplier is two"), Settings.HeadshotMultiplier, 2.0f);
    TestEqual(TEXT("Disabled headshots preserve normal damage"), TBHeadshot::CalculateDamage(10.0f, HeadHit, Settings), 10.0f);
    Settings.bCanHeadshot = true;
    TestEqual(TEXT("Enabled head hit doubles damage"), TBHeadshot::CalculateDamage(10.0f, HeadHit, Settings), 20.0f);
    Settings.HeadshotMultiplier = 2.5f;
    TestEqual(TEXT("Configured multiplier changes head damage"), TBHeadshot::CalculateDamage(10.0f, HeadHit, Settings), 25.0f);

    FHitResult BodyHit = HeadHit;
    BodyHit.BoneName = TEXT("pelvis");
    TestEqual(TEXT("Body hit preserves normal damage"), TBHeadshot::CalculateDamage(10.0f, BodyHit, Settings), 10.0f);
    BodyHit.BoneName = NAME_None;
    TestEqual(TEXT("Missing bone does not grant bonus damage"), TBHeadshot::CalculateDamage(10.0f, BodyHit, Settings), 10.0f);
    FHitResult CapsuleHit(Player, Player->GetCapsuleComponent(), HeadHit.ImpactPoint, HeadHit.ImpactNormal);
    CapsuleHit.BoneName = HeadHit.BoneName;
    TestEqual(TEXT("A capsule cannot masquerade as the head body"), TBHeadshot::CalculateDamage(10.0f, CapsuleHit, Settings), 10.0f);
    AActor* Other = Fixture.World->SpawnActor<AActor>();
    FHitResult OtherHit(Other, nullptr, FVector::ZeroVector, FVector::UpVector);
    OtherHit.BoneName = HeadHit.BoneName;
    TestEqual(TEXT("Non-player targets do not receive headshot bonus"), TBHeadshot::CalculateDamage(10.0f, OtherHit, Settings), 10.0f);
    const float InvalidMultipliers[] = { 0.0f, -2.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::max() };
    for (const float Multiplier : InvalidMultipliers)
    {
        Settings.HeadshotMultiplier = Multiplier;
        TestEqual(TEXT("Invalid or overflowing multiplier falls back to normal damage"), TBHeadshot::CalculateDamage(10.0f, HeadHit, Settings), 10.0f);
    }

    TestNotNull(TEXT("Hitscan BP exposes headshot settings"), FindFProperty<FStructProperty>(UTBGameplayAbility_Hitscan::StaticClass(), TEXT("HeadshotSettings")));
    TestNotNull(TEXT("Projectile ability BP exposes headshot settings"), FindFProperty<FStructProperty>(UTBGameplayAbility_Projectile::StaticClass(), TEXT("HeadshotSettings")));
    TestNull(TEXT("Melee ability has no headshot setting"), FindFProperty<FStructProperty>(UTBGameplayAbility_Melee::StaticClass(), TEXT("HeadshotSettings")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHeadshotProjectileSnapshotTest, "Develrocket.Combat.Headshot.ProjectileSnapshotAndDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBHeadshotProjectileSnapshotTest::RunTest(const FString& Parameters)
{
    TBHeadshotTest::FTestWorld Fixture;
    if (!TestTrue(TEXT("Projectile headshot fixture initializes"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* AttackerASC = nullptr;
    UTBAbilitySystemComponent* FirstASC = nullptr;
    UTBAbilitySystemComponent* SecondASC = nullptr;
    ATBCrow* Attacker = Fixture.SpawnPlayer(FVector(-2000.0, 0.0, 100.0), AttackerASC);
    ATBCrow* First = Fixture.SpawnPlayer(FVector(0.0, 0.0, 100.0), FirstASC);
    ATBCrow* Second = Fixture.SpawnPlayer(FVector(2000.0, 0.0, 100.0), SecondASC);
    if (!TestTrue(TEXT("Damage source and two real targets initialize"), Attacker && AttackerASC && First && FirstASC && Second && SecondASC)) return false;
    Fixture.BeginPlay();
    FHitResult FirstHeadHit;
    FHitResult SecondHeadHit;
    const bool bFirstHeadHit = Fixture.TraceHead(First, FirstHeadHit, *this);
    const bool bSecondHeadHit = Fixture.TraceHead(Second, SecondHeadHit, *this);
    if (!TestTrue(TEXT("Both targets provide real Physics Asset head hits"), bFirstHeadHit && bSecondHeadHit)) return false;

    // 단일 충돌 관통 투사체에 실제 명중 결과를 전달하여 피해 경로 검증
    const FTransform SpawnTransform(FRotator::ZeroRotator, FVector(0.0, 4000.0, 100.0));
    ATBProjectile* Projectile = Fixture.World->SpawnActorDeferred<ATBProjectile>(ATBProjectile::StaticClass(), SpawnTransform, Attacker, Attacker, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    const FObjectPropertyBase* MeshProperty = FindFProperty<FObjectPropertyBase>(ATBProjectile::StaticClass(), TEXT("ProjectileMesh"));
    const FBoolProperty* PiercingProperty = FindFProperty<FBoolProperty>(ATBProjectile::StaticClass(), TEXT("bPiercing"));
    UStaticMeshComponent* Mesh = Projectile && MeshProperty ? Cast<UStaticMeshComponent>(MeshProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!TestTrue(TEXT("Transient projectile and collision shape are available"), Projectile && Mesh && Sphere && PiercingProperty)) return false;
    Mesh->SetStaticMesh(Sphere);
    PiercingProperty->SetPropertyValue_InContainer(Projectile, true);
    Projectile->FinishSpawning(SpawnTransform);
    FTBHeadshotSettings Settings;
    Settings.bCanHeadshot = true;
    Settings.HeadshotMultiplier = 2.0f;
    if (!TestTrue(TEXT("Projectile snapshots settings before launch"), Projectile->InitializeAttackDamage(Attacker, 10.0f, { ATBCrow::StaticClass() }, false, false, Settings))) return false;
    Settings.bCanHeadshot = false;
    Settings.HeadshotMultiplier = 9.0f;
    if (!TestTrue(TEXT("Initialized projectile launches"), Projectile->Launch())) return false;
    const auto Blood = [](const UTBAbilitySystemComponent* ASC) { return ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };
    const float FirstBefore = Blood(FirstASC);
    const float SecondBefore = Blood(SecondASC);
    Mesh->OnComponentBeginOverlap.Broadcast(Mesh, First, First->GetMesh(), INDEX_NONE, true, FirstHeadHit);
    TestEqual(TEXT("Head hit uses the copied two-times multiplier after source settings change"), FirstBefore - Blood(FirstASC), 20.0f);
    Mesh->OnComponentBeginOverlap.Broadcast(Mesh, First, First->GetMesh(), INDEX_NONE, true, FirstHeadHit);
    TestEqual(TEXT("Repeated contact cannot apply headshot damage twice"), FirstBefore - Blood(FirstASC), 20.0f);
    Mesh->OnComponentBeginOverlap.Broadcast(Mesh, Second, Second->GetMesh(), INDEX_NONE, true, SecondHeadHit);
    TestEqual(TEXT("Second target gets the same bonus without multiplying stored base damage"), SecondBefore - Blood(SecondASC), 20.0f);
    TestFalse(TEXT("Launched projectile settings cannot be initialized again"), Projectile->InitializeAttackDamage(Attacker, 10.0f, { ATBCrow::StaticClass() }, false, false, Settings));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHeadshotPhysicsAssetFitTest, "Develrocket.Combat.Headshot.PhysicsAssetFit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBHeadshotPhysicsAssetFitTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Isolated Physics Asset fit world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    };
    World->InitializeActorsForPlay(FURL());

    struct FCharacterCase
    {
        const TCHAR* Name;
        const TCHAR* ClassPath;
        float HeadCenterHeight;
    };
    const FCharacterCase Characters[] = {
        { TEXT("Crow"), TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_Crow.BP_Crow_C"), 6.0f },
        { TEXT("Amanai"), TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_Amanai.BP_Amanai_C"), 6.0f }
    };
    const FName PreservedLimbBodies[] = { TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r") };
    const FName RemovedCrowBodies[] = { TEXT("feather_joint_helper_side_l"), TEXT("feather_joint_helper_back_l"),
        TEXT("feather_joint_helper_back_r"), TEXT("weapon_l"), TEXT("gun_barrel"), TEXT("hat") };

    for (int32 CharacterIndex = 0; CharacterIndex < UE_ARRAY_COUNT(Characters); ++CharacterIndex)
    {
        const FCharacterCase& Character = Characters[CharacterIndex];
        const UClass* PlayerClass = LoadClass<ATBPlayer>(nullptr, Character.ClassPath);
        const ATBPlayer* DefaultPlayer = PlayerClass ? PlayerClass->GetDefaultObject<ATBPlayer>() : nullptr;
        const USkeletalMeshComponent* DefaultMesh = DefaultPlayer ? DefaultPlayer->GetMesh() : nullptr;
        USkeletalMesh* SkeletalMesh = DefaultMesh ? DefaultMesh->GetSkeletalMeshAsset() : nullptr;
        UPhysicsAsset* PhysicsAsset = DefaultMesh ? DefaultMesh->GetPhysicsAsset() : nullptr;
        const TArray<FName>* HeadBones = TBHeadshotTest::GetHeadshotBones(DefaultPlayer);
        if (!TestTrue(FString::Printf(TEXT("%s mesh, Physics Asset and headshot settings load"), Character.Name),
            SkeletalMesh && PhysicsAsset && HeadBones && !HeadBones->IsEmpty())) return false;

        for (const FName& Bone : PreservedLimbBodies)
        {
            TestTrue(FString::Printf(TEXT("%s preserves the anatomical %s body"), Character.Name, *Bone.ToString()), PhysicsAsset->FindBodyIndex(Bone) != INDEX_NONE);
        }
        if (CharacterIndex == 0)
        {
            for (const FName& Bone : RemovedCrowBodies)
            {
                TestEqual(FString::Printf(TEXT("Crow excludes decorative or weapon body %s"), *Bone.ToString()), PhysicsAsset->FindBodyIndex(Bone), INDEX_NONE);
            }
        }

        // 공용 Skeleton 포즈 대신 실제 메시의 reference pose로 물리 바디 배치
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        AActor* Target = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
        if (!TestNotNull(FString::Printf(TEXT("%s ref-pose target spawns"), Character.Name), Target)) return false;
        USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Target, NAME_None, RF_Transient);
        Target->AddInstanceComponent(Mesh);
        Target->SetRootComponent(Mesh);
        Mesh->SetSkeletalMeshAsset(SkeletalMesh);
        Mesh->SetPhysicsAsset(PhysicsAsset);
        Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Mesh->SetForceRefPose(true);
        Mesh->SetDisablePostProcessBlueprint(true);
        Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Mesh->SetCollisionObjectType(ECC_Pawn);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
        FTransform MeshTransform = DefaultMesh->GetRelativeTransform();
        MeshTransform.AddToTranslation(FVector(CharacterIndex * 1000.0, 0.0, 0.0));
        Mesh->SetWorldTransform(MeshTransform);
        Mesh->RegisterComponent();
        Mesh->InitAnim(true);
        Mesh->RefreshBoneTransforms();
        Mesh->RecreatePhysicsState();
        if (!TestTrue(FString::Printf(TEXT("%s has anatomical head and torso bones"), Character.Name),
            Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE)) return false;

        const FVector HeadCenter = Mesh->GetBoneLocation(TEXT("head")) + MeshTransform.TransformVectorNoScale(FVector(0.0, 0.0, Character.HeadCenterHeight));
        const FVector TorsoCenter = Mesh->GetBoneLocation(TEXT("spine_03"));
        const FVector ViewDirections[] = { FVector(0.0, 1.0, 0.0), FVector(-1.0, 0.0, 0.0), FVector(1.0, 0.0, 0.0) };
        const TCHAR* ViewNames[] = { TEXT("front"), TEXT("left"), TEXT("right") };
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TBHeadshotAssetFitTest), false);
        for (int32 ViewIndex = 0; ViewIndex < UE_ARRAY_COUNT(ViewDirections); ++ViewIndex)
        {
            const FVector Direction = MeshTransform.TransformVectorNoScale(ViewDirections[ViewIndex]).GetSafeNormal();
            FHitResult Hit;
            const bool bHit = World->LineTraceSingleByChannel(Hit, HeadCenter + Direction * 300.0, HeadCenter - Direction * 300.0, ECC_GameTraceChannel2, Query);
            const bool bHeadHit = bHit && Hit.GetActor() == Target && Hit.GetComponent() == Mesh && HeadBones->Contains(Hit.BoneName);
            if (!TestTrue(FString::Printf(TEXT("%s %s anatomical head ray first hits a configured head body"), Character.Name, ViewNames[ViewIndex]), bHeadHit))
            {
                AddInfo(FString::Printf(TEXT("Fixed head ray: Center=%s Direction=%s Hit=%d Bone=%s Point=%s"),
                    *HeadCenter.ToString(), *Direction.ToString(), bHit, *Hit.BoneName.ToString(), *Hit.ImpactPoint.ToString()));
            }
        }

        const FVector Front = MeshTransform.TransformVectorNoScale(ViewDirections[0]).GetSafeNormal();
        FHitResult TorsoHit;
        const bool bTorsoHit = World->LineTraceSingleByChannel(TorsoHit, TorsoCenter + Front * 300.0, TorsoCenter - Front * 300.0, ECC_GameTraceChannel2, Query);
        TestTrue(FString::Printf(TEXT("%s frontal torso ray remains a normal body hit"), Character.Name),
            bTorsoHit && TorsoHit.GetActor() == Target && TorsoHit.GetComponent() == Mesh && !TorsoHit.BoneName.IsNone() && !HeadBones->Contains(TorsoHit.BoneName));
    }
    return true;
}

#endif
