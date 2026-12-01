#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Roll.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/Player/AN_TBRollStealth.h"
#include "Character/Player/TBCrow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBStealthComponent.h"
#include "CoreGlobals.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TBGameplayTags.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBRollStealthTest, "Develrocket.Combat.Roll.StealthDuringRoll",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBRollStealthTest::RunTest(const FString& Parameters)
{
    UClass* PlayerClass = LoadClass<ATBCrow>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_Crow.BP_Crow_C"));
    UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_TBPlayerState_Crow.BP_TBPlayerState_Crow_C"));
    UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Crow.DA_Crow"));
    if (!TestTrue(TEXT("Real Crow gameplay assets are available"), PlayerClass && StateClass && ClassData)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Isolated roll world"), World)) return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    TWeakObjectPtr<UTBAbilitySystemComponent> WeakASC;
    const uint64 SavedFrameCounter = GFrameCounter;
    ON_SCOPE_EXIT
    {
        if (UTBAbilitySystemComponent* ASC = WeakASC.Get()) ASC->CancelAllAbilities();
        World->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
        GFrameCounter = SavedFrameCounter;
    };
    World->InitializeActorsForPlay(FURL());
    UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();

    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ATBCrow* Player = World->SpawnActor<ATBCrow>(PlayerClass, FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, Spawn);
    ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    const FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
    if (!TestTrue(TEXT("Crow, PlayerState and controller spawn"), Player && State && Controller && ASCProperty)) return false;
    Controller->Possess(Player);
    State->SetOwner(Controller);
    Player->SetPlayerState(State);
    UTBAbilitySystemComponent* ASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
    if (!TestNotNull(TEXT("Actual player ASC"), ASC)) return false;
    WeakASC = ASC;
    ASCProperty->SetObjectPropertyValue_InContainer(Player, ASC);
    ASC->InitAbilityActorInfo(State, Player);
    Player->GetMesh()->InitAnim(true);
    Player->GetFirstPersonMesh()->InitAnim(true);
    Player->GetMesh()->RefreshBoneTransforms();
    State->SetSelectedClassData(ClassData);
    State->InitializeGameplayData();
    ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 10000.0f);
    ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1000.0f);
    // 실제 캐릭터의 상태 중단 경로와 은신의 ASC 구독 연결
    Player->OnRep_PlayerState();
    UTBStealthComponent* Stealth = Player->GetStealthComponent();
    if (!TestTrue(TEXT("Crow gameplay data and stealth component initialize"), State->IsGameplayDataInitialized() && Stealth)) return false;
    Stealth->InitializeAbilitySystem(ASC);

    FGameplayAbilitySpecHandle RollHandle;
    UTBGameplayAbility_Roll* Roll = nullptr;
    for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
    {
        if (Spec.Ability && Spec.Ability->IsA<UTBGameplayAbility_Roll>())
        {
            RollHandle = Spec.Handle;
            Roll = Cast<UTBGameplayAbility_Roll>(Spec.GetPrimaryInstance());
            break;
        }
    }
    if (!TestTrue(TEXT("DA grants an instanced roll ability"), RollHandle.IsValid() && Roll)) return false;
    const FFloatProperty* DistanceProperty = FindFProperty<FFloatProperty>(Roll->GetClass(), TEXT("RollDistanceMultiplier"));
    if (!TestNotNull(TEXT("Roll exposes the distance multiplier"), DistanceProperty)) return false;
    // 에셋 튜닝값은 유지하고 실행 인스턴스에 비기본 배율을 설정해 전달 경로 검증
    constexpr float TestDistanceMultiplier = 1.25f;
    DistanceProperty->SetPropertyValue_InContainer(Roll, TestDistanceMultiplier);
    const FObjectPropertyBase* MontageProperty = FindFProperty<FObjectPropertyBase>(Roll->GetClass(), TEXT("ThirdPersonMontage"));
    UAnimMontage* Montage = MontageProperty ? Cast<UAnimMontage>(MontageProperty->GetObjectPropertyValue_InContainer(Roll)) : nullptr;
    USkeletalMeshComponent* Mesh = Player->GetMesh();
    UAnimInstance* AnimInstance = Mesh->GetAnimInstance();
    if (!TestTrue(TEXT("Actual roll has its third-person montage and animation instance"), Montage && AnimInstance)) return false;
    const FAnimNotifyEvent* StealthEvent = Montage->Notifies.FindByPredicate([](const FAnimNotifyEvent& Event)
    {
        return Event.Notify && Event.Notify->IsA<UAN_TBRollStealth>();
    });
    if (!TestNotNull(TEXT("The actual roll montage contains its stealth notify"), StealthEvent)) return false;
    UAN_TBRollStealth* StealthNotify = Cast<UAN_TBRollStealth>(StealthEvent->Notify);
    const float NotifyPosition = StealthEvent->GetTriggerTime();
    if (!TestTrue(TEXT("Stealth notify occurs after activation and before montage end"), NotifyPosition > 0.0f && NotifyPosition < Montage->GetPlayLength())) return false;
    const FAnimNotifyEventReference NotifyReference(StealthEvent, Montage);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->bEnableUpdateRateOptimizations = false;
    const auto AdvanceMontageTo = [&](float TargetPosition) -> bool
    {
        const float Position = AnimInstance->Montage_GetPosition(Montage);
        const float EffectiveRate = AnimInstance->Montage_GetPlayRate(Montage) * Montage->RateScale * Mesh->GlobalAnimRateScale;
        if (!TestTrue(TEXT("Roll montage advances forward toward the notify"), FMath::IsFinite(EffectiveRate) && EffectiveRate > 0.0f && TargetPosition > Position)) return false;
        ++GFrameCounter;
        Mesh->TickAnimation((TargetPosition - Position) / EffectiveRate, true);
        Mesh->RefreshBoneTransforms();
        Mesh->ConditionallyDispatchQueuedAnimEvents();
        return TestTrue(TEXT("Actual animation ticking reaches the requested montage position"), FMath::IsNearlyEqual(AnimInstance->Montage_GetPosition(Montage), TargetPosition, 0.002f));
    };
    const auto ClearRollCooldown = [&]()
    {
        const FGameplayTagContainer* CooldownTags = Roll->GetCooldownTags();
        if (!CooldownTags || CooldownTags->IsEmpty()) return;
        const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(*CooldownTags);
        for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(Query)) ASC->RemoveActiveGameplayEffect(Handle);
    };
    const auto ActivateRoll = [&](bool bReachStealthNotify = true) -> bool
    {
        ClearRollCooldown();
        if (!TestTrue(TEXT("Actual roll activates"), ASC->TryActivateAbility(RollHandle))) return false;
        if (!TestTrue(TEXT("Roll is still active before its montage finishes"), Roll->IsActive())) return false;
        TestTrue(TEXT("Active roll owns its rolling state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Rolling));
        TestFalse(TEXT("New roll activation waits for the notify and clears any previous stealth"), Stealth->IsStealthed());
        TestEqual(TEXT("No stealth tag is granted immediately at roll activation"), ASC->GetTagCount(TBGameplayTags::State_Stealthed), 0);
        TestTrue(TEXT("The montage task applies the roll distance multiplier at runtime"), FMath::IsNearlyEqual(Player->GetAnimRootMotionTranslationScale(), TestDistanceMultiplier));
        StealthNotify->Notify(Player->GetFirstPersonMesh(), Montage, NotifyReference);
        TestFalse(TEXT("The same notify on the first-person mesh cannot start stealth"), Stealth->IsStealthed());
        TestFalse(TEXT("First-person notify does not grant a stealth tag"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stealthed));
        if (!bReachStealthNotify) return true;

        // 저장된 노티파이 시점을 기준으로 실제 몽타주를 전진시켜 호출 경로 검증
        const float StartPosition = AnimInstance->Montage_GetPosition(Montage);
        if (!TestTrue(TEXT("The notify lies ahead of the playing montage"), NotifyPosition > StartPosition)) return false;
        const float Margin = FMath::Min(0.01f, (NotifyPosition - StartPosition) * 0.25f);
        if (!AdvanceMontageTo(NotifyPosition - Margin)) return false;
        TestFalse(TEXT("Roll remains visible immediately before the authored notify"), Stealth->IsStealthed());
        if (!AdvanceMontageTo(NotifyPosition + Margin)) return false;
        TestTrue(TEXT("Roll remains active when the notify starts stealth"), Roll->IsActive());
        TestTrue(TEXT("Actual third-person montage notify starts stealth during the roll"), Stealth->IsStealthed());
        TestEqual(TEXT("The third-person notify grants exactly one stealth tag"), ASC->GetTagCount(TBGameplayTags::State_Stealthed), 1);
        return true;
    };

    TestFalse(TEXT("Crow begins outside stealth"), Stealth->IsStealthed());
    if (!ActivateRoll(false)) return false;
    ASC->CancelAbilityHandle(RollHandle);
    TestFalse(TEXT("Cancellation before the notify cannot grant stealth on ability end"), Stealth->IsStealthed());
    TestFalse(TEXT("Cancellation before the notify leaves no stealth tag"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stealthed));
    if (!ActivateRoll()) return false;
    Roll->MarkMovementCancelForStealth();
    ASC->CancelAbilityHandle(RollHandle);
    TestFalse(TEXT("Movement cancellation ends the roll"), Roll->IsActive());
    TestTrue(TEXT("Movement cancellation preserves the stealth granted by the notify"), Stealth->IsStealthed());
    TestEqual(TEXT("Movement cancellation preserves one stealth tag"), ASC->GetTagCount(TBGameplayTags::State_Stealthed), 1);
    TestTrue(TEXT("Movement cancellation restores normal root-motion translation"), FMath::IsNearlyEqual(Player->GetAnimRootMotionTranslationScale(), 1.0f));

    // 같은 어빌리티 인스턴스를 다시 사용해 이전 이동 취소 상태가 새 구르기에 남지 않는지 확인
    if (!ActivateRoll()) return false;
    ASC->CancelAbilityHandle(RollHandle);
    TestFalse(TEXT("Ordinary cancellation ends the next roll"), Roll->IsActive());
    TestFalse(TEXT("Ordinary cancellation removes this roll's stealth"), Stealth->IsStealthed());
    TestEqual(TEXT("Ordinary cancellation removes the owned stealth tag"), ASC->GetTagCount(TBGameplayTags::State_Stealthed), 0);
    TestTrue(TEXT("Ordinary cancellation restores normal root-motion translation"), FMath::IsNearlyEqual(Player->GetAnimRootMotionTranslationScale(), 1.0f));

    if (!ActivateRoll()) return false;
    ASC->AddLooseGameplayTag(TBGameplayTags::State_Stunned);
    TestFalse(TEXT("Stun interrupts the active roll through the character's common state path"), Roll->IsActive());
    TestFalse(TEXT("Stun immediately ends roll stealth"), Stealth->IsStealthed());
    TestFalse(TEXT("Stun removes the stealth tag"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stealthed));
    ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Stunned);
    TestFalse(TEXT("Stun expiry cannot restart stealth"), Stealth->IsStealthed());
    ASC->CancelAbilityHandle(RollHandle);

    if (!ActivateRoll()) return false;
    ASC->AddLooseGameplayTag(TBGameplayTags::State_Dead);
    TestFalse(TEXT("Death immediately ends roll stealth"), Stealth->IsStealthed());
    TestFalse(TEXT("Death removes the stealth tag"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Stealthed));
    ASC->CancelAbilityHandle(RollHandle);
    TestFalse(TEXT("Ending a dead player's roll cannot regrant stealth"), Stealth->IsStealthed());
    return true;
}

#endif
