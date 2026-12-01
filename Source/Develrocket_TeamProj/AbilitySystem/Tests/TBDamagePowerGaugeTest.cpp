#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBPlayerState.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBDamagePowerGaugeTest, "Develrocket.Combat.PowerGauge.ChargeAndDecay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBDamagePowerGaugeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated power gauge world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	const uint64 OriginalFrameCounter = GFrameCounter;
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = OriginalFrameCounter;
	};

	ATBPlayerState* State = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Authoritative player state"), State)) return false;

	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.Tick(0.0f);
	const auto AdvanceTime = [&TimerManager](float Seconds)
	{
		++GFrameCounter;
		TimerManager.Tick(Seconds);
	};

	State->RecordDamageDealt(10.0f);
	TestEqual(TEXT("Ten damage grants ten power by default"), State->GetPowerPoints(), 10.0f);
	State->RecordDamageDealt(30.5f);
	TestEqual(TEXT("A larger hit grants proportionally more power"), State->GetPowerPoints(), 40.5f);
	State->RecordDamageDealt(100.0f);
	TestEqual(TEXT("Power clamps at the cap"), State->GetPowerPoints(), 100.0f);
	TestEqual(TEXT("Full power increases damage by 50 percent"), State->GetPowerDamageMultiplier(), 1.5f);

	AdvanceTime(3.0f);
	State->RecordDamageDealt(5.0f);
	AdvanceTime(4.0f);
	TestEqual(TEXT("A hit at full power postpones decay"), State->GetPowerPoints(), 100.0f);
	AdvanceTime(1.05f);
	TestEqual(TEXT("Power decays by eight per second"), State->GetPowerPoints(), 92.0f);

	State->RecordDamageDealt(8.0f);
	AdvanceTime(3.0f);
	TestEqual(TEXT("A hit during decay refills power and pauses depletion"), State->GetPowerPoints(), 100.0f);
	AdvanceTime(15.0f);
	TestEqual(TEXT("Power eventually decays to zero"), State->GetPowerPoints(), 0.0f);
	TestEqual(TEXT("Zero power restores base damage"), State->GetPowerDamageMultiplier(), 1.0f);

	ATBLevelManager* LevelManager = World->SpawnActor<ATBLevelManager>();
	State = World->SpawnActor<ATBPlayerState>();
	ATBPlayerState* OtherState = World->SpawnActor<ATBPlayerState>();
	if (!TestTrue(TEXT("Level manager and two player states spawn"), LevelManager && State && OtherState)) return false;

	const FStructProperty* SettingsProperty = FindFProperty<FStructProperty>(ATBLevelManager::StaticClass(), TEXT("PowerGaugeSettings"));
	if (!TestTrue(TEXT("Shared power gauge settings are editable on the placed level manager"),
		SettingsProperty && SettingsProperty->Struct == FTBPowerGaugeSettings::StaticStruct()
			&& SettingsProperty->HasAllPropertyFlags(CPF_Edit | CPF_DisableEditOnTemplate)))
	{
		return false;
	}
	FTBPowerGaugeSettings* Settings = SettingsProperty->ContainerPtrToValuePtr<FTBPowerGaugeSettings>(LevelManager);
	Settings->MaxPowerPoints = 40.0f;
	Settings->PowerPerDamage = 0.5f;
	Settings->MaxPowerDamageBonus = 0.75f;
	Settings->PowerDecayDelay = 2.0f;
	Settings->PowerDecayPerSecond = 4.0f;
	Settings->PowerRetentionOnDeath = 0.5f;

	State->RecordDamageDealt(40.0f);
	OtherState->RecordDamageDealt(10.0f);
	OtherState->RecordDamageDealt(30.0f);
	TestEqual(TEXT("The same total damage grants the same power across hits and players"), OtherState->GetPowerPoints(), State->GetPowerPoints());
	TestEqual(TEXT("Both player states use the level's damage bonus"), OtherState->GetPowerDamageMultiplier(), State->GetPowerDamageMultiplier());
	TestEqual(TEXT("Custom charge fills half of the custom cap"), State->GetPowerGaugeRatio(), 0.5f);
	TestEqual(TEXT("Half charge grants half of the custom damage bonus"), State->GetPowerDamageMultiplier(), 1.375f);
	State->RecordDamageDealt(50.0f);
	TestEqual(TEXT("Custom max power caps the gauge"), State->GetPowerPoints(), 40.0f);
	AdvanceTime(2.0f);
	TestEqual(TEXT("Custom inactivity delay holds the charge"), State->GetPowerPoints(), 40.0f);
	State->RecordDamageDealt(0.0f);
	State->RecordDamageDealt(-20.0f);
	TestEqual(TEXT("Non-positive damage does not change power"), State->GetPowerPoints(), 40.0f);
	AdvanceTime(1.05f);
	TestEqual(TEXT("Non-positive damage does not postpone decay"), State->GetPowerPoints(), 36.0f);
	State->AddMatchDeath();
	TestEqual(TEXT("Custom retention keeps half of the current charge"), State->GetPowerPoints(), 18.0f);

	Settings->MaxPowerDamageBonus = 0.0f;
	ATBPlayerState* ZeroBonusState = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Player state for a zero bonus"), ZeroBonusState)) return false;
	ZeroBonusState->RecordDamageDealt(40.0f);
	TestEqual(TEXT("Gauge fill is independent of the damage bonus"), ZeroBonusState->GetPowerGaugeRatio(), 0.5f);
	TestEqual(TEXT("Zero damage bonus keeps base damage"), ZeroBonusState->GetPowerDamageMultiplier(), 1.0f);
	return true;
}

#endif
