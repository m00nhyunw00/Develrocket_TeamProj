#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/Player/TBGameplayAbility_HoldAction.h"
#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Player/TBBlackwood.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TBGameplayTags.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSprintCostTest, "Develrocket.Combat.Blackwood.SprintCost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSprintCostTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBBlackwood>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_Blackwood.BP_Blackwood_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_TBPlayerState_Blackwood.BP_TBPlayerState_Blackwood_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Blackwood.DA_Blackwood"));
	if (!TestTrue(TEXT("Real Blackwood gameplay assets are available"), PlayerClass && StateClass && ClassData)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated sprint cost world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UTBAbilitySystemComponent* ASC = nullptr;
	const uint64 OriginalFrameCounter = GFrameCounter;
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC)) ASC->CancelAllAbilities();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = OriginalFrameCounter;
	};
	World->InitializeActorsForPlay(FURL());
	UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transient;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATBBlackwood* Player = World->SpawnActor<ATBBlackwood>(PlayerClass, FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
	ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
	AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
	if (!TestTrue(TEXT("Transient Blackwood ownership actors spawn"), Player && State && Controller)) return false;
	Controller->Possess(Player);
	State->SetOwner(Controller);
	Player->SetPlayerState(State);
	ASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
	FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
	if (!TestTrue(TEXT("PlayerState ASC and character binding are available"), ASC && ASCProperty)) return false;
	ASCProperty->SetObjectPropertyValue_InContainer(Player, ASC);
	ASC->InitAbilityActorInfo(State, Player);
	Player->GetMesh()->InitAnim(true);
	Player->GetFirstPersonMesh()->InitAnim(true);
	Player->GetMesh()->RefreshBoneTransforms();
	State->SetSelectedClassData(ClassData);
	State->InitializeGameplayData();
	State->InitializeDeathEvents();
	if (!TestTrue(TEXT("Actual class gameplay data initializes"), State->IsGameplayDataInitialized())) return false;
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 200.0f);
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 100.0f);

	const auto FindHoldAbility = [&](const FGameplayTag& Tag) -> UTBGameplayAbility_HoldAction*
	{
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Tag))
			{
				return Cast<UTBGameplayAbility_HoldAction>(Spec.GetPrimaryInstance());
			}
		}
		return nullptr;
	};
	UTBGameplayAbility_HoldAction* Sprint = FindHoldAbility(TBGameplayTags::Ability_Combat_Mobility);
	UTBGameplayAbility_HoldAction* Aim = FindHoldAbility(TBGameplayTags::Ability_Combat_SecondaryAction);
	if (!TestTrue(TEXT("DA grants instanced sprint and aim abilities"), Sprint && Aim)) return false;
	const FBoolProperty* ImmediateCostProperty = FindFProperty<FBoolProperty>(UTBGameplayAbility_HoldAction::StaticClass(), TEXT("bApplyPeriodicCostOnActivate"));
	if (!TestNotNull(TEXT("Hold action exposes optional immediate upkeep"), ImmediateCostProperty)) return false;
	TestTrue(TEXT("Blackwood sprint enables immediate upkeep"), ImmediateCostProperty->GetPropertyValue_InContainer(Sprint));
	TestFalse(TEXT("Aim preserves the default delayed upkeep option"), ImmediateCostProperty->GetPropertyValue_InContainer(Aim));

	const auto Blood = [&]() { return ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };
	const auto SetBlood = [&](float Value) { ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), Value); };
	const auto Near = [&](const TCHAR* Label, float Actual, float Expected)
	{
		return TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Actual, Expected), FMath::IsNearlyEqual(Actual, Expected, 0.01f));
	};
	const auto PressSprint = [&]() { ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_Mobility); };
	const auto ReleaseSprint = [&]() { ASC->AbilityInputTagReleased(TBGameplayTags::Ability_Combat_Mobility); };
	// 격리 월드의 시간과 서버 비용 타이머만 전진
	const auto AdvanceTime = [&](float Seconds)
	{
		for (int32 Step = 0, Steps = FMath::RoundToInt(Seconds * 10.0f); Step < Steps; ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_TimeOnly, 0.1f);
			World->GetTimerManager().Tick(0.1f);
		}
	};
	World->GetTimerManager().Tick(0.0f);

	// 1초보다 짧은 입력을 반복해도 시작 비용은 매번 발생
	for (int32 Press = 0; Press < 3; ++Press)
	{
		PressSprint();
		if (!TestTrue(TEXT("Short sprint input starts the ability and state"), Sprint->IsActive() && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Sprinting))) return false;
		Near(TEXT("Every fresh press immediately pays two blood"), Blood(), 100.0f - 2.0f * (Press + 1));
		AdvanceTime(0.2f);
		ReleaseSprint();
		TestFalse(TEXT("Release ends a short sprint"), Sprint->IsActive());
		TestFalse(TEXT("Release removes the sprint state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Sprinting));
	}
	AdvanceTime(1.2f);
	Near(TEXT("Released short sprints leave no pending upkeep"), Blood(), 94.0f);

	SetBlood(100.0f);
	PressSprint();
	if (!TestTrue(TEXT("Sustained sprint starts"), Sprint->IsActive())) return false;
	Near(TEXT("Sustained sprint starts with one two-blood charge"), Blood(), 98.0f);
	AdvanceTime(0.9f);
	Near(TEXT("First second is already paid and does not charge early"), Blood(), 98.0f);
	AdvanceTime(0.2f);
	Near(TEXT("First upkeep boundary charges another two blood"), Blood(), 96.0f);
	AdvanceTime(1.0f);
	Near(TEXT("Following upkeep boundary charges another two blood"), Blood(), 94.0f);
	ReleaseSprint();
	AdvanceTime(1.2f);
	Near(TEXT("Release stops further sprint costs"), Blood(), 94.0f);

	SetBlood(2.0f);
	PressSprint();
	TestFalse(TEXT("Sprint refuses activation when paying two would exhaust blood"), Sprint->IsActive());
	Near(TEXT("Rejected activation does not partially charge blood"), Blood(), 2.0f);
	TestFalse(TEXT("Rejected activation leaves no sprint state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Sprinting));
	ReleaseSprint();

	SetBlood(3.0f);
	PressSprint();
	if (!TestTrue(TEXT("Three blood can pay for the first sprint second"), Sprint->IsActive())) return false;
	Near(TEXT("Initial payment preserves the final blood point"), Blood(), 1.0f);
	AdvanceTime(0.9f);
	TestTrue(TEXT("The already paid first second remains active"), Sprint->IsActive());
	AdvanceTime(0.2f);
	TestFalse(TEXT("Insufficient next payment ends sprint"), Sprint->IsActive());
	Near(TEXT("Insufficient upkeep preserves the final blood point"), Blood(), 1.0f);
	TestFalse(TEXT("Upkeep exhaustion does not trigger death"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	ReleaseSprint();

	SetBlood(10.0f);
	PressSprint();
	if (!TestTrue(TEXT("Sprint starts before a mid-sprint blood reduction"), Sprint->IsActive())) return false;
	SetBlood(2.0f);
	AdvanceTime(1.1f);
	TestFalse(TEXT("Blood loss below the next payment stops sprint"), Sprint->IsActive());
	TestFalse(TEXT("Cost exhaustion removes sprint state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Sprinting));
	Near(TEXT("Failed two-blood upkeep does not charge down to zero"), Blood(), 2.0f);
	AdvanceTime(1.1f);
	Near(TEXT("Automatic stop clears subsequent upkeep"), Blood(), 2.0f);
	ReleaseSprint();

	ASC->AddLooseGameplayTag(TBGameplayTags::State_Lobby);
	SetBlood(1.0f);
	PressSprint();
	if (!TestTrue(TEXT("Lobby permits sprint with one blood"), Sprint->IsActive())) return false;
	Near(TEXT("Lobby skips immediate sprint cost"), Blood(), 1.0f);
	AdvanceTime(2.1f);
	TestTrue(TEXT("Lobby keeps sprint active without affordable upkeep"), Sprint->IsActive());
	Near(TEXT("Lobby skips recurring sprint costs"), Blood(), 1.0f);
	ReleaseSprint();
	TestFalse(TEXT("Lobby sprint still stops on release"), Sprint->IsActive());
	ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Lobby);

	SetBlood(100.0f);
	ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_SecondaryAction);
	if (!TestTrue(TEXT("Existing aim still starts with its hold input"), Aim->IsActive())) return false;
	TestTrue(TEXT("Aim grants its existing state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Aiming));
	Near(TEXT("Sprint-only immediate cost does not charge aim"), Blood(), 100.0f);
	ASC->AbilityInputTagReleased(TBGameplayTags::Ability_Combat_SecondaryAction);
	TestFalse(TEXT("Aim still ends on release"), Aim->IsActive());
	TestFalse(TEXT("Aim release removes its state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Aiming));
	return true;
}

#endif
