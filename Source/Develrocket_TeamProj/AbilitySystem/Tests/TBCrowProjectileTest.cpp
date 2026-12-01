#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/Player/TBGameplayAbility_CrowBloodOrb.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/Player/ANS_TBActionCancelWindow.h"
#include "Character/Player/TBCrow.h"
#include "Character/Monster/TBMonster.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TBMeleeTraceComponent.h"
#include "CoreGlobals.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayCueManager.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "Projectiles/TBProjectile.h"
#include "TBGameplayTags.h"
#include "UObject/UnrealType.h"

namespace TBCrowProjectileTest
{
    // 실제 캐릭터·직업 데이터를 사용하는 격리 서버 월드
    struct FTestWorld
    {
        UWorld* World = nullptr;
        UClass* PlayerClass = nullptr;
        UClass* StateClass = nullptr;
        UTBCharacterClassData* ClassData = nullptr;
        TArray<TWeakObjectPtr<UTBAbilitySystemComponent>> AbilitySystems;
        uint64 SavedFrameCounter = GFrameCounter;

        ~FTestWorld()
        {
            for (const TWeakObjectPtr<UTBAbilitySystemComponent>& WeakASC : AbilitySystems)
            {
                if (UTBAbilitySystemComponent* ASC = WeakASC.Get()) ASC->CancelAllAbilities();
            }
            if (World)
            {
                // BeginPlay 이후 생성한 투사체·컴포넌트의 종료 콜백을 먼저 전달
                World->EndPlay(EEndPlayReason::Quit);
                GEngine->DestroyWorldContext(World);
                World->DestroyWorld(false);
            }
            GFrameCounter = SavedFrameCounter;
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
            FActorSpawnParameters Parameters;
            Parameters.ObjectFlags |= RF_Transient;
            Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            ATBCrow* Player = World->SpawnActor<ATBCrow>(PlayerClass, Location, FRotator::ZeroRotator, Parameters);
            ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
            AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
            FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
            if (!Player || !State || !Controller || !ASCProperty) return nullptr;
            Controller->Possess(Player);
            State->SetOwner(Controller);
            Player->SetPlayerState(State);
            OutASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
            if (!OutASC) return nullptr;
            AbilitySystems.Add(OutASC);
            ASCProperty->SetObjectPropertyValue_InContainer(Player, OutASC);
            OutASC->InitAbilityActorInfo(State, Player);
            Player->GetMesh()->InitAnim(true);
            Player->GetFirstPersonMesh()->InitAnim(true);
            Player->GetMesh()->RefreshBoneTransforms();
            State->SetSelectedClassData(ClassData);
            State->InitializeGameplayData();
            OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 10000.0f);
            OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1000.0f);
            // 실제 ASC 연결 경로를 통해 공통 상태 태그 구독까지 등록
            Player->OnRep_PlayerState();
            return State->IsGameplayDataInitialized() ? Player : nullptr;
        }

        // 이동·AI와 분리하여 충전·쿨타임·스턴의 실제 타이머만 전진
        void AdvanceTime(float Seconds)
        {
            float Remaining = Seconds;
            while (Remaining > UE_SMALL_NUMBER)
            {
                const float Step = FMath::Min(Remaining, 0.02f);
                ++GFrameCounter;
                World->Tick(LEVELTICK_TimeOnly, Step);
                World->GetTimerManager().Tick(Step);
                Remaining -= Step;
            }
        }

        TArray<ATBProjectile*> FlyingProjectiles() const
        {
            TArray<ATBProjectile*> Results;
            for (TActorIterator<ATBProjectile> It(World); It; ++It)
            {
                if (IsValid(*It) && !It->IsActorBeingDestroyed() && It->HasLaunched()) Results.Add(*It);
            }
            return Results;
        }

        UBoxComponent* AddBox(AActor* Owner, const FVector& Extent, ECollisionChannel ObjectType)
        {
            UBoxComponent* Box = NewObject<UBoxComponent>(Owner, NAME_None, RF_Transient);
            Owner->AddInstanceComponent(Box);
            if (Owner->GetRootComponent()) Box->SetupAttachment(Owner->GetRootComponent());
            else Owner->SetRootComponent(Box);
            Box->SetBoxExtent(Extent);
            Box->SetMobility(EComponentMobility::Movable);
            Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Box->SetCollisionObjectType(ObjectType);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Block);
            Box->RegisterComponent();
            return Box;
        }

        AActor* SpawnWall(const FVector& Location, const FVector& Extent)
        {
            FActorSpawnParameters Parameters;
            Parameters.ObjectFlags |= RF_Transient;
            AActor* Wall = World->SpawnActor<AActor>(AActor::StaticClass(), Location, FRotator::ZeroRotator, Parameters);
            if (!Wall) return nullptr;
            AddBox(Wall, Extent, ECC_WorldStatic);
            Wall->SetActorLocation(Location);
            return Wall;
        }

        // 피해 대상은 실제 Crow이며, 경계 판정을 위한 테스트 인스턴스의 형상만 단순화
        UBoxComponent* SetTargetGeometry(ATBCrow* Target, const FVector& Extent)
        {
            Target->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Target->GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            return AddBox(Target, Extent, ECC_Pawn);
        }
    };

    FGameplayAbilitySpec* FindAbility(UTBAbilitySystemComponent* ASC, const FGameplayTag& Tag)
    {
        for (FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
        {
            if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Tag)) return &Spec;
        }
        return nullptr;
    }

    bool IsAlive(const ATBProjectile* Projectile)
    {
        return IsValid(Projectile) && !Projectile->IsActorBeingDestroyed();
    }

    void MoveProjectile(ATBProjectile* Projectile, float Seconds)
    {
        if (IsAlive(Projectile))
        {
            if (UProjectileMovementComponent* Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>())
            {
                Movement->TickComponent(Seconds, LEVELTICK_All, nullptr);
            }
        }
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBCrowChargeLifecycleTest, "Develrocket.Combat.Crow.ChargeLifecycle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBCrowChargeLifecycleTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("Crow gameplay assets and isolated world are available"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* ASC = nullptr;
    ATBCrow* Player = Fixture.SpawnPlayer(FVector(0.0, 0.0, 100.0), ASC);
    if (!TestTrue(TEXT("Actual Crow gameplay data initializes"), Player && ASC)) return false;
    Fixture.World->SetBegunPlay(true);
    Fixture.World->GetTimerManager().Tick(0.0f);
    FGameplayAbilitySpec* Spec = FindAbility(ASC, TBGameplayTags::Ability_Combat_Skill2);
    UTBGameplayAbility_CrowBloodOrb* Ability = Spec ? Cast<UTBGameplayAbility_CrowBloodOrb>(Spec->GetPrimaryInstance()) : nullptr;
    if (!TestNotNull(TEXT("DA grants the instanced Crow blood-orb ability"), Ability)) return false;
    const FGameplayAbilitySpecHandle SkillHandle = Spec->Handle;
    const auto Near = [&](const TCHAR* Label, float Actual, float Expected, float Tolerance = 0.025f)
    {
        return TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Actual, Expected), FMath::IsNearlyEqual(Actual, Expected, Tolerance));
    };
    const auto Blood = [&]() { return ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };
    const auto Press = [&]() { ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_Skill2); };
    const auto Release = [&]() { ASC->AbilityInputTagReleased(TBGameplayTags::Ability_Combat_Skill2); };
    const auto ClearCooldown = [&]()
    {
        const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAllOwningTags(FGameplayTagContainer(TBGameplayTags::Cooldown_Skill2));
        for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(Query)) ASC->RemoveActiveGameplayEffect(Handle);
    };
    const auto CleanupFired = [&]()
    {
        ASC->CancelAbilityHandle(SkillHandle);
        for (ATBProjectile* Projectile : Fixture.FlyingProjectiles()) Projectile->Destroy();
        ClearCooldown();
    };

    Press();
    if (!TestTrue(TEXT("Press begins charging without firing"), Ability->IsActive() && Ability->IsCharging() && !Ability->HasFired())) return false;
    Near(TEXT("Charging pays blood once"), Blood(), 990.0f);
    TestFalse(TEXT("Charging has no active skill cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
    TestEqual(TEXT("Charging creates no flying projectile"), Fixture.FlyingProjectiles().Num(), 0);
    TestFalse(TEXT("Charging leaves movement available"), Player->IsMovementBlocked());
    TestFalse(TEXT("Charging leaves normal action/look state available"), Player->IsActionBlocked());

    const FGameplayTag BlockedInputTags[] = {TBGameplayTags::Ability_Combat_PrimaryAttack, TBGameplayTags::Ability_Combat_Melee, TBGameplayTags::Ability_Combat_Mobility, TBGameplayTags::Ability_Combat_SecondaryAction};
    for (const FGameplayTag& Tag : BlockedInputTags)
    {
        ASC->AbilityInputTagPressed(Tag);
        FGameplayAbilitySpec* Other = FindAbility(ASC, Tag);
        TestFalse(FString::Printf(TEXT("Charging blocks %s"), *Tag.ToString()), Other && Other->IsActive());
        ASC->AbilityInputTagReleased(Tag);
    }
    TestFalse(TEXT("Movement cannot cancel a charge"), Ability->CanCancelByInput(FGameplayTag(), true));
    TestTrue(TEXT("Blocked inputs preserve the charge"), Ability->IsCharging() && !Ability->HasFired());

    Release();
    if (!TestTrue(TEXT("Short press fires on release"), Ability->HasFired() && !Ability->IsCharging())) return false;
    Near(TEXT("Immediate release keeps minimum charge"), Ability->GetChargeAlpha(), 0.0f);
    Near(TEXT("Firing does not charge blood twice"), Blood(), 990.0f);
    Near(TEXT("Firing starts a full seven second cooldown"), Ability->GetCooldownTimeRemaining(), 7.0f);
    TArray<ATBProjectile*> Fired = Fixture.FlyingProjectiles();
    if (!TestEqual(TEXT("Short release launches exactly one projectile"), Fired.Num(), 1)) return false;
    ATBProjectile* FirstProjectile = Fired[0];
    Release();
    TestEqual(TEXT("Duplicate release cannot fire twice"), Fixture.FlyingProjectiles().Num(), 1);

    // 실제 몽타주의 ANS 구간에서 후딜만 취소하며 비행체·쿨타임 유지
    const FObjectPropertyBase* MontageProperty = FindFProperty<FObjectPropertyBase>(Ability->GetClass(), TEXT("ThirdPersonMontage"));
    UAnimMontage* Montage = MontageProperty ? Cast<UAnimMontage>(MontageProperty->GetObjectPropertyValue_InContainer(Ability)) : nullptr;
    UAnimInstance* AnimInstance = Player->GetMesh()->GetAnimInstance();
    bool bFoundCancelWindow = false;
    if (Montage && AnimInstance)
    {
        for (const FAnimNotifyEvent& Event : Montage->Notifies)
        {
            const UANS_TBActionCancelWindow* Window = Cast<UANS_TBActionCancelWindow>(Event.NotifyStateClass);
            if (!Window || !Window->bAllowMovementCancel) continue;
            const float Position = (Event.GetTriggerTime() + Event.GetEndTriggerTime()) * 0.5f;
            AnimInstance->Montage_SetPosition(Montage, Position);
            bFoundCancelWindow = true;
            for (const FGameplayTag& Tag : BlockedInputTags)
            {
                TestTrue(FString::Printf(TEXT("Post-fire ANS permits %s"), *Tag.ToString()), Ability->CanCancelByInput(Tag, false));
            }
            TestTrue(TEXT("Post-fire ANS permits movement cancel"), Ability->CanCancelByInput(FGameplayTag(), true));
            TestTrue(TEXT("ASC accepts the movement transition"), ASC->RequestActionTransition(FGameplayTag(), true));
            break;
        }
    }
    TestTrue(TEXT("Release montage contains the real movement cancel ANS"), bFoundCancelWindow);
    TestFalse(TEXT("Movement transition ends only the recovery ability"), Ability->IsActive());
    TestTrue(TEXT("Recovery cancel preserves the flying projectile"), IsAlive(FirstProjectile));
    Near(TEXT("Recovery cancel preserves the skill cooldown"), Ability->GetCooldownTimeRemaining(), 7.0f);
    Press();
    TestFalse(TEXT("Cooldown prevents a new charge"), Ability->IsActive());
    Near(TEXT("Rejected input does not spend blood"), Blood(), 990.0f);
    Fixture.AdvanceTime(6.9f);
    TestTrue(TEXT("Cooldown remains before seven seconds"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
    Fixture.AdvanceTime(0.2f);
    TestFalse(TEXT("Cooldown expires naturally after seven seconds"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));

    Press();
    if (!TestTrue(TEXT("A later charge activates"), Ability->IsCharging())) return false;
    Fixture.AdvanceTime(1.0f);
    Near(TEXT("One second is half charge"), Ability->GetChargeAlpha(), 0.5f);
    Fixture.AdvanceTime(1.1f);
    Near(TEXT("Two seconds cap the charge at one"), Ability->GetChargeAlpha(), 1.0f);
    TestFalse(TEXT("Reaching full charge does not immediately fire"), Ability->HasFired());
    Fixture.AdvanceTime(2.7f);
    TestTrue(TEXT("Charge can be held until the total five-second limit"), Ability->IsCharging());
    Fixture.AdvanceTime(0.3f);
    TestTrue(TEXT("Five-second limit fires automatically"), Ability->HasFired() && !Ability->IsCharging());
    TestEqual(TEXT("Automatic release creates only one flying projectile"), Fixture.FlyingProjectiles().Num(), 1);
    Near(TEXT("Automatic fire keeps maximum charge"), Ability->GetChargeAlpha(), 1.0f);
    Near(TEXT("Each charge pays one fixed ten blood cost"), Blood(), 980.0f);
    const float AutomaticCooldown = Ability->GetCooldownTimeRemaining();
    TestTrue(TEXT("Automatic fire begins its own seven second cooldown"), AutomaticCooldown > 6.8f && AutomaticCooldown <= 7.0f);
    Release();
    TestEqual(TEXT("Late key release after auto-fire cannot duplicate the projectile"), Fixture.FlyingProjectiles().Num(), 1);
    CleanupFired();

    const FGameplayTag InterruptTags[] = {TBGameplayTags::State_Stunned, TBGameplayTags::State_Dead};
    for (const FGameplayTag& InterruptTag : InterruptTags)
    {
        const float BeforeCharge = Blood();
        Press();
        if (!TestTrue(TEXT("Interruption scenario starts charging"), Ability->IsCharging())) return false;
        Fixture.AdvanceTime(0.25f);
        ASC->AddLooseGameplayTag(InterruptTag);
        TestFalse(FString::Printf(TEXT("%s aborts the charge"), *InterruptTag.ToString()), Ability->IsActive());
        TestFalse(TEXT("Forced interruption does not mark a shot fired"), Ability->HasFired());
        TestEqual(TEXT("Forced interruption creates no flying projectile"), Fixture.FlyingProjectiles().Num(), 0);
        TestFalse(TEXT("Forced interruption does not start a shot cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
        Near(TEXT("Forced interruption does not refund the start cost"), Blood(), BeforeCharge - 10.0f);
        ASC->RemoveLooseGameplayTag(InterruptTag);
        Release();
        Fixture.AdvanceTime(5.1f);
        TestEqual(TEXT("Interrupted auto-fire timer is removed"), Fixture.FlyingProjectiles().Num(), 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBExternalStunCombatTest, "Develrocket.Combat.Crow.StunInterruptsMonsterCombat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBExternalStunCombatTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("External stun fixture initializes"), Fixture.Initialize())) return false;
    UClass* MonsterClass = LoadClass<ATBMonster>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Monster/Boris/BP_Boris.BP_Boris_C"));
    UClass* CrowAbilityClass = LoadClass<UTBGameplayAbility_CrowBloodOrb>(nullptr, TEXT("/Game/_Game/Blueprints/AbilitySystem/Player/Crow/GA_CR_BloodOrb.GA_CR_BloodOrb_C"));
    const FClassProperty* StunProperty = CrowAbilityClass ? FindFProperty<FClassProperty>(CrowAbilityClass, TEXT("StunEffectClass")) : nullptr;
    UClass* StunClass = StunProperty ? Cast<UClass>(StunProperty->GetObjectPropertyValue_InContainer(CrowAbilityClass->GetDefaultObject())) : nullptr;
    if (!TestTrue(TEXT("Actual Boris and Crow stun effect assets are configured"), MonsterClass && StunClass)) return false;
    const UGameplayEffect* StunEffect = Cast<UGameplayEffect>(StunClass->GetDefaultObject());
    if (!TestTrue(TEXT("Configured Crow stun effect actually grants State.Stunned"), StunEffect && StunEffect->GetGrantedTags().HasTagExact(TBGameplayTags::State_Stunned))) return false;

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.ObjectFlags |= RF_Transient;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    SpawnParameters.bDeferConstruction = true;
    ATBMonster* Monster = Fixture.World->SpawnActor<ATBMonster>(MonsterClass, FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
    if (!TestNotNull(TEXT("Deferred Boris spawns for isolated control"), Monster)) return false;
    // 자동 AI의 BT·Blackboard 실행 없이 실제 ASC와 공격만 검증
    Monster->AutoPossessAI = EAutoPossessAI::Disabled;
    Monster->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, 100.0)));
    SpawnParameters.bDeferConstruction = false;
    AAIController* Controller = Fixture.World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
    if (!TestTrue(TEXT("Actual monster and isolated controller spawn"), Monster && Controller)) return false;
    Controller->Possess(Monster);
    Monster->GetMesh()->InitAnim(true);
    Monster->GetMesh()->RefreshBoneTransforms();
    UTBAbilitySystemComponent* ASC = Monster->GetTBAbilitySystemComponent();
    if (!TestNotNull(TEXT("Monster initializes its own ability system"), ASC)) return false;
    Fixture.AbilitySystems.Add(ASC);
    const bool bStarted = ASC->TryActivateAbilityByClass(Monster->GetMeleeAbilityClass());
    UGameplayAbility* Attack = ASC->GetAnimatingAbility();
    if (!TestTrue(TEXT("Actual Boris melee attack starts before external stun"), bStarted && Attack && Attack->IsActive())) return false;
    UTBMeleeTraceComponent* Trace = Monster->GetMeleeTraceComponent();
    Monster->BeginMeleeTrace(Monster->GetMesh());
    TestTrue(TEXT("Actual melee trace is running before stun"), Trace && Trace->IsComponentTickEnabled());
    Monster->GetCharacterMovement()->Velocity = FVector(300.0, 0.0, 0.0);
    Monster->AddMovementInput(FVector::ForwardVector, 1.0f, true);

    FGameplayEffectSpecHandle Stun = ASC->MakeOutgoingSpec(StunClass, 1.0f, ASC->MakeEffectContext());
    if (!TestTrue(TEXT("Crow's real duration stun spec can be made"), Stun.IsValid())) return false;
    Stun.Data->SetDuration(0.2f, true);
    const FActiveGameplayEffectHandle AppliedStun = ASC->ApplyGameplayEffectSpecToSelf(*Stun.Data.Get());
    if (!TestTrue(TEXT("Actual stun effect applies and grants its state immediately"), AppliedStun.WasSuccessfullyApplied() && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned))) return false;
    TestFalse(TEXT("External stun cancels an already active monster attack"), Attack->IsActive());
    TestFalse(TEXT("External stun stops an already active melee trace"), Trace && Trace->IsComponentTickEnabled());
    TestTrue(TEXT("External stun stops existing monster velocity"), Monster->GetVelocity().IsNearlyZero());
    TestTrue(TEXT("External stun clears queued monster movement input"), Monster->GetPendingMovementInputVector().IsNearlyZero());
    TestFalse(TEXT("A fresh monster attack is rejected while stunned"), ASC->TryActivateAbilityByClass(Monster->GetMeleeAbilityClass()));
    Fixture.AdvanceTime(0.3f);
    TestFalse(TEXT("External stun expires normally"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned));
    TestFalse(TEXT("Expired stun does not resurrect the cancelled attack"), Attack->IsActive());
    TestTrue(TEXT("Monster walking speed becomes available after stun"), Monster->GetCharacterMovement()->GetMaxSpeed() > 0.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBCrowChargeDamageTest, "Develrocket.Combat.Crow.ChargeDamageAndStun", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBCrowChargeDamageTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("Charged damage fixture initializes"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* ASC = nullptr;
    UTBAbilitySystemComponent* VictimASC = nullptr;
    ATBCrow* Attacker = Fixture.SpawnPlayer(FVector(0.0, 0.0, 100.0), ASC);
    ATBCrow* Victim = Fixture.SpawnPlayer(FVector(100.0, 1000.0, 100.0), VictimASC);
    if (!TestTrue(TEXT("Actual Crow source and target initialize"), Attacker && Victim && ASC && VictimASC)) return false;
    Fixture.SetTargetGeometry(Victim, FVector(3.0));
    Fixture.World->SetBegunPlay(true);
    Fixture.World->GetTimerManager().Tick(0.0f);
    FGameplayAbilitySpec* Spec = FindAbility(ASC, TBGameplayTags::Ability_Combat_Skill2);
    UTBGameplayAbility_CrowBloodOrb* Ability = Spec ? Cast<UTBGameplayAbility_CrowBloodOrb>(Spec->GetPrimaryInstance()) : nullptr;
    if (!TestNotNull(TEXT("Configured Crow E is granted"), Ability)) return false;
    const FGameplayAbilitySpecHandle SkillHandle = Spec->Handle;
    float BaseDamage = 0.0f;
    if (!TestTrue(TEXT("Crow Skill2 damage uses its gameplay data"), Attacker->GetAttackDamage(TBGameplayTags::Ability_Combat_Skill2, BaseDamage) && BaseDamage > 0.0f)) return false;
    const auto Near = [&](const TCHAR* Label, float Actual, float Expected)
    {
        return TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Actual, Expected), FMath::IsNearlyEqual(Actual, Expected, 0.05f));
    };

    for (const bool bFullCharge : {false, true})
    {
        Victim->SetActorLocation(FVector(100.0, 1000.0, 100.0));
        // 앞선 명중으로 획득한 Power 보너스를 포함한 이번 충전의 기준 피해
        if (!TestTrue(TEXT("Each charge snapshots the current gameplay damage including earned power"), Attacker->GetAttackDamage(TBGameplayTags::Ability_Combat_Skill2, BaseDamage) && BaseDamage > 0.0f)) return false;
        const float BeforeHit = VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
        ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_Skill2);
        if (!TestTrue(TEXT("Damage scenario begins a real charge"), Ability->IsCharging())) return false;
        if (bFullCharge) Fixture.AdvanceTime(2.1f);
        ASC->AbilityInputTagReleased(TBGameplayTags::Ability_Combat_Skill2);
        TArray<ATBProjectile*> Fired = Fixture.FlyingProjectiles();
        if (!TestEqual(TEXT("Damage scenario launches a single projectile"), Fired.Num(), 1)) return false;
        ATBProjectile* Projectile = Fired[0];
        const FObjectPropertyBase* MeshProperty = FindFProperty<FObjectPropertyBase>(Projectile->GetClass(), TEXT("ProjectileMesh"));
        const FObjectPropertyBase* CoreProperty = FindFProperty<FObjectPropertyBase>(Projectile->GetClass(), TEXT("CoreCollision"));
        UStaticMeshComponent* Mesh = MeshProperty ? Cast<UStaticMeshComponent>(MeshProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
        UStaticMeshComponent* Core = CoreProperty ? Cast<UStaticMeshComponent>(CoreProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
        if (!TestTrue(TEXT("Flight contains full-size damage mesh and smaller center mesh"), Mesh && Core)) return false;
        const float Diameter = bFullCharge ? 36.0f : 12.0f;
        Mesh->UpdateBounds();
        Core->UpdateBounds();
        Near(TEXT("Charge determines the actual damage mesh diameter"), Mesh->Bounds.BoxExtent.GetMax() * 2.0f, Diameter);
        Near(TEXT("Charge also scales the smaller destruction mesh"), Core->Bounds.BoxExtent.GetMax() * 2.0f, Diameter * 0.7f);
        Victim->SetActorLocation(Projectile->GetActorLocation() + Projectile->GetActorForwardVector() * 100.0f);
        Victim->GetCharacterMovement()->Velocity = FVector(200.0, 50.0, 0.0);
        Victim->AddMovementInput(FVector::ForwardVector, 1.0f, true);
        MoveProjectile(Projectile, 0.1f);
        const float AfterHit = VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
        Near(TEXT("Charge damage is applied through the real player damage effect"), BeforeHit - AfterHit, BaseDamage * (bFullCharge ? 2.0f : 1.0f));
        TestFalse(TEXT("Successful charged damage destroys its projectile"), IsAlive(Projectile));
        TestTrue(TEXT("Successful damage grants the configured stun"), VictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned));
        TestTrue(TEXT("Stun immediately removes movement velocity"), Victim->GetVelocity().IsNearlyZero());
        TestTrue(TEXT("Stun clears queued movement input"), Victim->GetPendingMovementInputVector().IsNearlyZero());
        Fixture.AdvanceTime((bFullCharge ? 1.0f : 0.2f) - 0.05f);
        TestTrue(TEXT("Stun remains before its configured expiry"), VictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned));
        Fixture.AdvanceTime(0.1f);
        TestFalse(TEXT("Stun expires at the charge-dependent duration"), VictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Stunned));
        ASC->CancelAbilityHandle(SkillHandle);
        const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAllOwningTags(FGameplayTagContainer(TBGameplayTags::Cooldown_Skill2));
        for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(Query)) ASC->RemoveActiveGameplayEffect(Handle);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSeparatedProjectileCollisionTest, "Develrocket.Combat.Projectile.SeparatedCollision", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSeparatedProjectileCollisionTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("Separated collision fixture initializes"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* AttackerASC = nullptr;
    UTBAbilitySystemComponent* VictimASC = nullptr;
    ATBCrow* Attacker = Fixture.SpawnPlayer(FVector(-2000.0, 0.0, 100.0), AttackerASC);
    ATBCrow* Victim = Fixture.SpawnPlayer(FVector(100.0, 17.0, 100.0), VictimASC);
    if (!TestTrue(TEXT("Real attacking and receiving damage actors initialize"), Attacker && Victim && AttackerASC && VictimASC)) return false;
    Fixture.SetTargetGeometry(Victim, FVector(2.0));
    Fixture.World->SetBegunPlay(true);
    UClass* ProjectileClass = LoadClass<ATBProjectile>(nullptr, TEXT("/Game/_Game/Blueprints/Projectiles/BP_CrowBloodOrb.BP_CrowBloodOrb_C"));
    if (!TestNotNull(TEXT("Actual Crow projectile asset"), ProjectileClass)) return false;
    const auto SpawnProjectile = [&]() -> ATBProjectile*
    {
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        Spawn.Owner = Attacker;
        Spawn.Instigator = Attacker;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ATBProjectile* Projectile = Fixture.World->SpawnActor<ATBProjectile>(ProjectileClass, FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, Spawn);
        if (!Projectile) return nullptr;
        if (!Projectile->SetFlightDiameter(36.0f) || !Projectile->InitializeAttackDamage(Attacker, 10.0f, {ATBCrow::StaticClass()}, false) || !Projectile->Launch())
        {
            Projectile->Destroy();
            return nullptr;
        }
        return Projectile;
    };
    const auto Blood = [&]() { return VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };

    // 큰 피해 형상만 벽 가장자리를 스치면 작은 중심 형상은 계속 이동
    Victim->SetActorLocation(FVector(100.0, 1000.0, 100.0));
    AActor* GrazeWall = Fixture.SpawnWall(FVector(100.0, 17.0, 100.0), FVector(5.0, 1.0, 50.0));
    ATBProjectile* Projectile = SpawnProjectile();
    if (!TestTrue(TEXT("Grazing scenario creates its wall and projectile"), GrazeWall && Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestTrue(TEXT("Outer-only wall contact preserves the projectile"), IsAlive(Projectile));
    if (IsAlive(Projectile))
    {
        TestTrue(TEXT("Grazing projectile passes the obstacle"), Projectile->GetActorLocation().X > 110.0);
        Projectile->Destroy();
    }
    GrazeWall->Destroy();

    AActor* CenterWall = Fixture.SpawnWall(FVector(100.0, 0.0, 100.0), FVector(5.0, 50.0, 50.0));
    Projectile = SpawnProjectile();
    if (!TestTrue(TEXT("Center-block scenario spawns"), CenterWall && Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestFalse(TEXT("The smaller center shape destroys the projectile on a wall"), IsAlive(Projectile));
    CenterWall->Destroy();

    // 300cm 이동 구간의 외곽 명중: 프레임 끝 Overlap만으로는 지나치는 대상
    Victim->SetActorLocation(FVector(100.0, 17.0, 100.0));
    const float BeforeOuterHit = Blood();
    Projectile = SpawnProjectile();
    if (!TestNotNull(TEXT("Swept outer-hit projectile"), Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestTrue(TEXT("Swept full-size shape damages an outer-only target"), Blood() < BeforeOuterHit);
    TestFalse(TEXT("Successful outer damage destroys the projectile"), IsAlive(Projectile));

    VictimASC->AddLooseGameplayTag(TBGameplayTags::State_Invulnerable);
    const float BeforeRejectedHit = Blood();
    Projectile = SpawnProjectile();
    if (!TestNotNull(TEXT("Invulnerable outer-hit projectile"), Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestEqual(TEXT("Invulnerability rejects outer damage"), Blood(), BeforeRejectedHit);
    TestTrue(TEXT("Rejected outer-only damage keeps the projectile flying"), IsAlive(Projectile));
    if (IsAlive(Projectile)) Projectile->Destroy();

    Victim->SetActorLocation(FVector(100.0, 0.0, 100.0));
    Projectile = SpawnProjectile();
    if (!TestNotNull(TEXT("Invulnerable center-hit projectile"), Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestEqual(TEXT("Center contact still cannot damage an invulnerable target"), Blood(), BeforeRejectedHit);
    TestFalse(TEXT("Center block destroys even when damage was rejected"), IsAlive(Projectile));
    VictimASC->RemoveLooseGameplayTag(TBGameplayTags::State_Invulnerable);

    // 외곽 구체가 벽 뒤 대상을 먼저 포함해도 가림 검사로 피해 차단
    Victim->SetActorLocation(FVector(105.0, 0.0, 100.0));
    AActor* Cover = Fixture.SpawnWall(FVector(95.0, 0.0, 100.0), FVector(1.0, 50.0, 50.0));
    const float BeforeCover = Blood();
    Projectile = SpawnProjectile();
    if (!TestTrue(TEXT("Occlusion scenario spawns"), Cover && Projectile)) return false;
    MoveProjectile(Projectile, 0.1f);
    TestEqual(TEXT("Expanded damage shape cannot hurt a target behind a thin wall"), Blood(), BeforeCover);
    TestFalse(TEXT("The wall still destroys the center shape"), IsAlive(Projectile));
    Cover->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSwordWaveSeparatedPiercingTest, "Develrocket.Combat.Projectile.SwordWaveSeparatedPiercing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSwordWaveSeparatedPiercingTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("Piercing crescent fixture initializes"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* AttackerASC = nullptr;
    UTBAbilitySystemComponent* FirstASC = nullptr;
    UTBAbilitySystemComponent* SecondASC = nullptr;
    UTBAbilitySystemComponent* InvulnerableASC = nullptr;
    ATBCrow* Attacker = Fixture.SpawnPlayer(FVector(-2000.0, 0.0, 100.0), AttackerASC);
    ATBCrow* First = Fixture.SpawnPlayer(FVector(0.0, -10000.0, 100.0), FirstASC);
    ATBCrow* Second = Fixture.SpawnPlayer(FVector(0.0, -12000.0, 100.0), SecondASC);
    ATBCrow* Invulnerable = Fixture.SpawnPlayer(FVector(0.0, -14000.0, 100.0), InvulnerableASC);
    if (!TestTrue(TEXT("Piercing uses real initialized damage actors"), Attacker && AttackerASC && First && FirstASC && Second && SecondASC && Invulnerable && InvulnerableASC)) return false;
    UBoxComponent* FirstBox = Fixture.SetTargetGeometry(First, FVector(2.0));
    UBoxComponent* SecondBox = Fixture.SetTargetGeometry(Second, FVector(2.0));
    UBoxComponent* InvulnerableBox = Fixture.SetTargetGeometry(Invulnerable, FVector(2.0));
    InvulnerableASC->AddLooseGameplayTag(TBGameplayTags::State_Invulnerable);
    Fixture.World->SetBegunPlay(true);
    UClass* ProjectileClass = LoadClass<ATBProjectile>(nullptr, TEXT("/Game/_Game/Blueprints/Projectiles/BP_SwordWave.BP_SwordWave_C"));
    if (!TestNotNull(TEXT("Actual piercing crescent asset"), ProjectileClass)) return false;
    const FBoolProperty* PiercingProperty = FindFProperty<FBoolProperty>(ProjectileClass, TEXT("bPiercing"));
    const FBoolProperty* SeparateProperty = FindFProperty<FBoolProperty>(ProjectileClass, TEXT("bUseSeparateDamageCollision"));
    if (!TestTrue(TEXT("Crescent collision settings are reflected"), PiercingProperty && SeparateProperty)) return false;
    if (!TestTrue(TEXT("Saved crescent asset enables separated Pawn piercing"), PiercingProperty->GetPropertyValue_InContainer(ProjectileClass->GetDefaultObject()) && SeparateProperty->GetPropertyValue_InContainer(ProjectileClass->GetDefaultObject()))) return false;
    const auto SpawnProjectile = [&]() -> ATBProjectile*
    {
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        Spawn.Owner = Attacker;
        Spawn.Instigator = Attacker;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        return Fixture.World->SpawnActor<ATBProjectile>(ProjectileClass, FVector(0.0, 4000.0, 100.0), FRotator::ZeroRotator, Spawn);
    };
    ATBProjectile* Projectile = SpawnProjectile();
    if (!TestNotNull(TEXT("Piercing crescent spawns"), Projectile)) return false;
    const FObjectPropertyBase* MeshProperty = FindFProperty<FObjectPropertyBase>(ProjectileClass, TEXT("ProjectileMesh"));
    const FObjectPropertyBase* CoreProperty = FindFProperty<FObjectPropertyBase>(ProjectileClass, TEXT("CoreCollision"));
    UStaticMeshComponent* Mesh = MeshProperty ? Cast<UStaticMeshComponent>(MeshProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
    UStaticMeshComponent* Core = CoreProperty ? Cast<UStaticMeshComponent>(CoreProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
    UProjectileMovementComponent* Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>();
    if (!TestTrue(TEXT("Piercing moves its separate core"), Mesh && Core && Movement && Movement->UpdatedComponent == Core)) return false;
    TestTrue(TEXT("Piercing core ignores Pawn while full shape still collects damage"), Core->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore && Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Overlap);
    Mesh->UpdateBounds();
    Core->UpdateBounds();
    const FVector InitialCenter = Mesh->Bounds.Origin;
    const FVector CoverExtent = Mesh->Bounds.BoxExtent + Core->Bounds.BoxExtent + (Mesh->Bounds.Origin - Core->Bounds.Origin).GetAbs() + FVector(10.0);
    const double Spacing = CoverExtent.X * 4.0 + 100.0;
    const FVector TargetExtent(2.0, CoverExtent.Y, CoverExtent.Z);
    // 초기 대상은 초승달의 빈 중앙이 아닌 실제 외곽·중심 형상 모두와 겹치도록 구성
    FirstBox->SetBoxExtent(CoverExtent);
    SecondBox->SetBoxExtent(TargetExtent);
    InvulnerableBox->SetBoxExtent(TargetExtent);
    First->SetActorLocation(InitialCenter);
    Second->SetActorLocation(InitialCenter + FVector(Spacing, 0.0, 0.0));
    Invulnerable->SetActorLocation(InitialCenter + FVector(Spacing * 2.0, 0.0, 0.0));
    const auto Blood = [](const UTBAbilitySystemComponent* ASC) { return ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };
    const auto DamageEquals = [&](const TCHAR* Label, float Before, const UTBAbilitySystemComponent* ASC, float Expected)
    {
        return TestTrue(Label, FMath::IsNearlyEqual(Before - Blood(ASC), Expected, 0.025f));
    };
    const float FirstBefore = Blood(FirstASC);
    const float SecondBefore = Blood(SecondASC);
    const float InvulnerableBefore = Blood(InvulnerableASC);
    if (!TestTrue(TEXT("Piercing initializes and launches through the common pipeline"), Projectile->InitializeAttackDamage(Attacker, 10.0f, {ATBCrow::StaticClass()}, false) && Projectile->Launch())) return false;
    DamageEquals(TEXT("Initial overlap applies damage exactly once"), FirstBefore, FirstASC, 10.0f);
    if (!TestTrue(TEXT("Initial overlap cannot destroy a piercing projectile"), IsAlive(Projectile))) return false;
    const FVector Start = Projectile->GetActorLocation();
    const FVector Delta(Spacing * 3.0, 0.0, 0.0);
    const FQuat Rotation = Core->GetComponentQuat();
    Movement->MoveUpdatedComponent(Delta, Rotation, true);
    DamageEquals(TEXT("A second Pawn receives one hit in the same flight"), SecondBefore, SecondASC, 10.0f);
    DamageEquals(TEXT("Invulnerable Pawn takes no damage"), InvulnerableBefore, InvulnerableASC, 0.0f);
    if (!TestTrue(TEXT("Piercing survives both damaged and invulnerable center contacts"), IsAlive(Projectile))) return false;
    TestTrue(TEXT("Piercing traverses the complete Pawn segment"), Projectile->GetActorLocation().Equals(Start + Delta, 0.1));
    Movement->MoveUpdatedComponent(-Delta, Rotation, true);
    Movement->MoveUpdatedComponent(Delta, Rotation, true);
    DamageEquals(TEXT("Reentering the initially overlapping Pawn cannot repeat damage"), FirstBefore, FirstASC, 10.0f);
    DamageEquals(TEXT("Reentering the subsequent Pawn cannot repeat damage"), SecondBefore, SecondASC, 10.0f);
    TestTrue(TEXT("Repeated Pawn intersections preserve flight"), IsAlive(Projectile));
    if (IsAlive(Projectile)) Projectile->Destroy();

    // 하나의 고속 스윕에서 앞 대상 피해 후 벽 소멸, 벽 뒤 대상 보호
    FirstBox->SetBoxExtent(TargetExtent);
    First->SetActorLocation(InitialCenter + FVector(Spacing, 0.0, 0.0));
    Second->SetActorLocation(InitialCenter + FVector(Spacing * 3.0, 0.0, 0.0));
    Invulnerable->SetActorLocation(FVector(0.0, -14000.0, 100.0));
    AActor* Wall = Fixture.SpawnWall(InitialCenter + FVector(Spacing * 2.0, 0.0, 0.0), TargetExtent);
    Projectile = SpawnProjectile();
    if (!TestTrue(TEXT("Piercing wall scenario spawns"), Wall && Projectile)) return false;
    Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>();
    if (!TestNotNull(TEXT("Wall scenario uses real swept projectile movement"), Movement)) return false;
    const float BeforeFrontWall = Blood(FirstASC);
    const float BeforeBehindWall = Blood(SecondASC);
    if (!TestTrue(TEXT("Wall scenario launches"), Projectile->InitializeAttackDamage(Attacker, 10.0f, {ATBCrow::StaticClass()}, false) && Projectile->Launch())) return false;
    Movement->MoveUpdatedComponent(FVector(Spacing * 4.0, 0.0, 0.0), Projectile->GetActorQuat(), true);
    DamageEquals(TEXT("Piercing damages the Pawn before the wall"), BeforeFrontWall, FirstASC, 10.0f);
    DamageEquals(TEXT("The same sweep cannot damage a Pawn behind the wall"), BeforeBehindWall, SecondASC, 0.0f);
    TestFalse(TEXT("World geometry still destroys a piercing crescent"), IsAlive(Projectile));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSwordWaveSeparatedShapeTest, "Develrocket.Combat.Projectile.SwordWaveSeparatedShape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSwordWaveSeparatedShapeTest::RunTest(const FString& Parameters)
{
    using namespace TBCrowProjectileTest;
    FTestWorld Fixture;
    if (!TestTrue(TEXT("Sword-wave fixture initializes"), Fixture.Initialize())) return false;
    UTBAbilitySystemComponent* ASC = nullptr;
    ATBCrow* Attacker = Fixture.SpawnPlayer(FVector(-2000.0, 0.0, 100.0), ASC);
    if (!TestTrue(TEXT("Sword-wave damage owner initializes"), Attacker && ASC)) return false;
    Fixture.World->SetBegunPlay(true);
    UClass* ProjectileClass = LoadClass<ATBProjectile>(nullptr, TEXT("/Game/_Game/Blueprints/Projectiles/BP_SwordWave.BP_SwordWave_C"));
    if (!TestNotNull(TEXT("Real crescent projectile asset"), ProjectileClass)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    Spawn.Owner = Attacker;
    Spawn.Instigator = Attacker;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ATBProjectile* Projectile = Fixture.World->SpawnActor<ATBProjectile>(ProjectileClass, FVector(0.0, 4000.0, 100.0), FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Actual crescent projectile spawns"), Projectile)) return false;
    const FObjectPropertyBase* MeshProperty = FindFProperty<FObjectPropertyBase>(ProjectileClass, TEXT("ProjectileMesh"));
    const FObjectPropertyBase* CoreProperty = FindFProperty<FObjectPropertyBase>(ProjectileClass, TEXT("CoreCollision"));
    UStaticMeshComponent* Mesh = MeshProperty ? Cast<UStaticMeshComponent>(MeshProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
    UStaticMeshComponent* Core = CoreProperty ? Cast<UStaticMeshComponent>(CoreProperty->GetObjectPropertyValue_InContainer(Projectile)) : nullptr;
    if (!TestTrue(TEXT("Crescent has both full-size and core meshes"), Mesh && Core && Mesh->GetStaticMesh() && Core->GetStaticMesh())) return false;
    TestEqual(TEXT("Destruction core uses the original crescent mesh asset"), Core->GetStaticMesh(), Mesh->GetStaticMesh());
    UBodySetup* Body = Mesh->GetStaticMesh()->GetBodySetup();
    if (!TestNotNull(TEXT("Crescent has authored simple collision"), Body)) return false;
    TestTrue(TEXT("Crescent preserves multiple convex pieces"), Body->AggGeom.ConvexElems.Num() > 1);
    TestEqual(TEXT("Crescent destruction is not replaced by a sphere"), Body->AggGeom.SphereElems.Num(), 0);
    Mesh->UpdateBounds();
    Core->UpdateBounds();
    TestTrue(TEXT("Crescent core scales all axes of its original shape by seventy percent"), Core->Bounds.BoxExtent.Equals(Mesh->Bounds.BoxExtent * 0.7, 0.05));
    UProjectileMovementComponent* Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>();
    if (!TestTrue(TEXT("Crescent movement sweeps the smaller root"), Movement && Movement->UpdatedComponent == Core && Projectile->GetRootComponent() == Core)) return false;
    if (!TestTrue(TEXT("Crescent launches through the common damage pipeline"), Projectile->InitializeAttackDamage(Attacker, 10.0f, {ATBCrow::StaticClass()}, false) && Projectile->Launch())) return false;

    // 원본 convex 내부점으로 실제 외곽 접촉·중심 비접촉 경로 구성
    AActor* Wall = Fixture.SpawnWall(FVector(0.0, 10000.0, 100.0), FVector(1.0));
    if (!TestNotNull(TEXT("Small obstacle for a crescent edge graze"), Wall)) return false;
    const FVector Delta(400.0, 0.0, 0.0);
    const FVector Start = Core->GetComponentLocation();
    const FQuat Rotation = Core->GetComponentQuat();
    FComponentQueryParams Query(TEXT("TBSwordWaveGrazeTest"), Projectile);
    Query.AddIgnoredActor(Attacker);
    const FCollisionResponseContainer OriginalResponses = Mesh->GetCollisionResponseToChannels();
    Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    bool bFoundOuterOnlyPath = false;
    for (const FKConvexElem& Convex : Body->AggGeom.ConvexElems)
    {
        if (Convex.VertexData.IsEmpty()) continue;
        FVector Center = FVector::ZeroVector;
        for (const FVector& Vertex : Convex.VertexData) Center += Vertex;
        Center /= Convex.VertexData.Num();
        for (const FVector& Vertex : Convex.VertexData)
        {
            const FVector LocalPoint = FMath::Lerp(Center, Vertex, 0.85);
            const FVector WorldPoint = Mesh->GetComponentTransform().TransformPosition(Convex.GetTransform().TransformPosition(LocalPoint));
            Wall->SetActorLocation(WorldPoint + FVector(200.0, 0.0, 0.0));
            TArray<FHitResult> OuterHits;
            TArray<FHitResult> CoreHits;
            Fixture.World->ComponentSweepMultiByChannel(OuterHits, Mesh, Start, Start + Delta, Rotation, ECC_GameTraceChannel4, Query);
            Fixture.World->ComponentSweepMultiByChannel(CoreHits, Core, Start, Start + Delta, Rotation, ECC_GameTraceChannel4, Query);
            const auto HitWall = [Wall](const FHitResult& Hit) { return Hit.GetActor() == Wall; };
            if (OuterHits.ContainsByPredicate(HitWall) && !CoreHits.ContainsByPredicate(HitWall))
            {
                bFoundOuterOnlyPath = true;
                break;
            }
        }
        if (bFoundOuterOnlyPath) break;
    }
    Mesh->SetCollisionResponseToChannels(OriginalResponses);
    if (!TestTrue(TEXT("Authored crescent geometry has a confirmed outer-only wall contact"), bFoundOuterOnlyPath)) return false;
    Movement->MoveUpdatedComponent(Delta, Rotation, true);
    TestTrue(TEXT("Crescent edge-only obstacle contact preserves its flight"), IsAlive(Projectile));
    if (IsAlive(Projectile))
    {
        TestTrue(TEXT("Crescent traverses the grazing segment"), Projectile->GetActorLocation().X >= Start.X + Delta.X - 1.0);
        Projectile->Destroy();
    }
    return true;
}

#endif
