#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/Player/TBGameplayAbility_AutoFire.h"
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
#include "TimerManager.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBAutoFireTest, "Develrocket.Combat.Blackwood.AutoFireLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBAutoFireTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBBlackwood>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_Blackwood.BP_Blackwood_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_TBPlayerState_Blackwood.BP_TBPlayerState_Blackwood_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Blackwood.DA_Blackwood"));
	if (!TestTrue(TEXT("Real Blackwood gameplay assets are available"), PlayerClass && StateClass && ClassData)) return false;

	// 에디터 레벨과 분리한 로컬 권한 월드
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated automatic fire world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UTBAbilitySystemComponent* ASC = nullptr;
	FDelegateHandle ShotDelegate;
	const uint64 OriginalFrameCounter = GFrameCounter;
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->OnPrimaryShotFired.Remove(ShotDelegate);
			ASC->CancelAllAbilities();
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = OriginalFrameCounter;
	};
	World->InitializeActorsForPlay(FURL());
	UGameplayCueManager* CueManager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	CueManager->InitializeRuntimeObjectLibrary();
	// 격리 월드 종료 뒤 지연 실행되지 않도록 이번 공격 Cue만 동기 로드
	UClass* AttackCueClass = Cast<UClass>(CueManager->StreamableManager.LoadSynchronous(
		FSoftObjectPath(TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/GCN_BW_AttackVisual.GCN_BW_AttackVisual_C"))));
	if (!TestNotNull(TEXT("Blackwood shot cue is loaded before the isolated world fires"), AttackCueClass)) return false;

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
	if (!TestTrue(TEXT("Test pawn is locally controlled"), Player->IsLocallyControlled())) return false;
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 200.0f);
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 100.0f);
	ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetMaxLoadedBloodAttribute(), 100.0f);
	ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetLoadedBloodAttribute(), 100.0f);

	UTBGameplayAbility_AutoFire* AutoFire = nullptr;
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(TBGameplayTags::Ability_Combat_AutoFire))
		{
			AutoFire = Cast<UTBGameplayAbility_AutoFire>(Spec.GetPrimaryInstance());
			break;
		}
	}
	if (!TestNotNull(TEXT("Blackwood data grants the automatic fire controller"), AutoFire)) return false;
	int32 ShotCount = 0;
	ShotDelegate = ASC->OnPrimaryShotFired.AddLambda([&ShotCount]() { ++ShotCount; });
	const auto Ammo = [&]() { return ASC->GetNumericAttribute(UTBPlayerAttributeSet::GetLoadedBloodAttribute()); };
	const auto SetAmmo = [&](float Value) { ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetLoadedBloodAttribute(), Value); };
	const auto Near = [&](const TCHAR* Label, float Actual, float Expected)
	{
		return TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Actual, Expected), FMath::IsNearlyEqual(Actual, Expected, 0.01f));
	};
	// 격리 월드의 쿨다운과 발사 요청 타이머만 전진
	const auto AdvanceTime = [&](float Seconds)
	{
		for (int32 Step = 0, Steps = FMath::RoundToInt(Seconds * 100.0f); Step < Steps; ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_TimeOnly, 0.01f);
			World->GetTimerManager().Tick(0.01f);
		}
	};
	World->GetTimerManager().Tick(0.0f);

	// 최초 한 발과 중복 누름 방지
	Player->StartPrimaryAttack();
	if (!TestTrue(TEXT("Press starts automatic fire and immediately fires one shot"), AutoFire->IsActive() && ShotCount == 1)) return false;
	const float CostPerShot = 100.0f - Ammo();
	if (!TestTrue(TEXT("The actual attack pays a positive ammo cost"), CostPerShot > 0.0f)) return false;
	Player->StartPrimaryAttack();
	TestEqual(TEXT("Repeated start does not duplicate the initial shot"), ShotCount, 1);
	Near(TEXT("Repeated start does not charge extra ammo"), Ammo(), 100.0f - CostPerShot);
	AdvanceTime(0.85f);
	TestTrue(TEXT("Held input fires multiple cooldown-limited shots"), ShotCount >= 3);
	Near(TEXT("Every shot pays exactly the existing shot cost"), Ammo(), 100.0f - CostPerShot * ShotCount);
	Near(TEXT("The controller adds no blood upkeep"), ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()), 100.0f);

	// 입력 해제 이후 예약된 반복 요청 제거
	Player->StopPrimaryAttack();
	TestFalse(TEXT("Release ends the hold controller immediately"), AutoFire->IsActive());
	const int32 ReleasedShots = ShotCount;
	const float ReleasedAmmo = Ammo();
	AdvanceTime(0.65f);
	TestEqual(TEXT("Release leaves no delayed shots"), ShotCount, ReleasedShots);
	Near(TEXT("Release leaves no delayed ammo costs"), Ammo(), ReleasedAmmo);

	// 탄약 부족 중 입력 유지와 자원 복구 후 재개
	SetAmmo(0.0f);
	Player->StartPrimaryAttack();
	TestTrue(TEXT("Empty magazine can keep the automatic input active"), AutoFire->IsActive());
	AdvanceTime(0.45f);
	TestEqual(TEXT("Empty magazine never fires"), ShotCount, ReleasedShots);
	Near(TEXT("Empty magazine never spends negative ammo"), Ammo(), 0.0f);
	SetAmmo(100.0f);
	AdvanceTime(0.25f);
	TestTrue(TEXT("Restored ammo resumes fire without a new press"), ShotCount > ReleasedShots);

	// 강제 상태 중단 후 태그가 사라져도 자동 재시작 방지
	ASC->AddLooseGameplayTag(TBGameplayTags::State_Stunned);
	TestFalse(TEXT("Stun interrupts the hold controller"), AutoFire->IsActive());
	const int32 InterruptedShots = ShotCount;
	const float InterruptedAmmo = Ammo();
	AdvanceTime(0.45f);
	ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Stunned);
	AdvanceTime(0.45f);
	TestEqual(TEXT("Removing stun does not restart a terminated controller"), ShotCount, InterruptedShots);
	Near(TEXT("Interruption clears pending ammo costs"), Ammo(), InterruptedAmmo);
	Player->StopPrimaryAttack();
	Player->StartPrimaryAttack();
	TestTrue(TEXT("A fresh press starts after interruption"), AutoFire->IsActive());
	TestEqual(TEXT("A fresh press fires exactly one new initial shot"), ShotCount, InterruptedShots + 1);
	Player->StopPrimaryAttack();
	return true;
}

#endif
