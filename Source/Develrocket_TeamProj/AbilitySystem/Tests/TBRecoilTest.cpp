#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/Player/TBCrow.h"
#include "Components/BoxComponent.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBRecoilTest, "Develrocket.Combat.Recoil.PersistentAim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBRecoilTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBCrow>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_Crow.BP_Crow_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Crow/BP_TBPlayerState_Crow.BP_TBPlayerState_Crow_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Crow.DA_Crow"));
	if (!TestTrue(TEXT("Crow assets are available"), PlayerClass && StateClass && ClassData)) return false;

	// 실제 레벨과 에셋의 값을 변경하지 않는 격리 월드
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Recoil test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UTBAbilitySystemComponent* ASC = nullptr;
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC)) ASC->CancelAllAbilities();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->InitializeActorsForPlay(FURL());

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transient;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATBCrow* Player = World->SpawnActor<ATBCrow>(PlayerClass, FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
	ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
	APlayerController* Controller = World->SpawnActor<APlayerController>(APlayerController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
	if (!TestTrue(TEXT("Player and ownership actors spawn"), Player && State && Controller)) return false;
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Player);
	State->SetOwner(Controller);
	Player->SetPlayerState(State);
	ASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
	FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
	if (!TestTrue(TEXT("Player ASC binding exists"), ASC && ASCProperty)) return false;
	ASCProperty->SetObjectPropertyValue_InContainer(Player, ASC);
	ASC->InitAbilityActorInfo(State, Player);
	State->SetSelectedClassData(ClassData);
	State->InitializeGameplayData();
	if (!TestTrue(TEXT("Local player gameplay data initializes"), Player->IsLocallyControlled() && State->IsGameplayDataInitialized())) return false;

	// 발당 상한과 조준 배율을 명시하여 BP 튜닝값과 독립적으로 회귀 검사
	FFloatProperty* MultiplierProperty = FindFProperty<FFloatProperty>(PlayerClass, TEXT("RecoilMultiplier"));
	FFloatProperty* MaxPitchProperty = FindFProperty<FFloatProperty>(PlayerClass, TEXT("MaxRecoilPitch"));
	FFloatProperty* AimMultiplierProperty = FindFProperty<FFloatProperty>(PlayerClass, TEXT("AimRecoilMultiplier"));
	FBoolProperty* DeadProperty = FindFProperty<FBoolProperty>(PlayerClass, TEXT("bPawnDead"));
	if (!TestTrue(TEXT("Recoil settings and death state exist"), MultiplierProperty && MaxPitchProperty && AimMultiplierProperty && DeadProperty)) return false;
	MultiplierProperty->SetPropertyValue_InContainer(Player, 5.0f);
	MaxPitchProperty->SetPropertyValue_InContainer(Player, 3.0f);
	AimMultiplierProperty->SetPropertyValue_InContainer(Player, 0.5f);
	Controller->SetControlRotation(FRotator::ZeroRotator);

	AActor* Wall = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(1000.0, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
	if (!TestNotNull(TEXT("Trace target"), Wall)) return false;
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(10.0, 100.0, 1000.0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(1000.0, 0.0, 100.0));
	const FHitResult FirstHit = Player->TraceHitscanShot(FGameplayTag(), FGameplayTag(), 2000.0f, false, false);
	TestTrue(TEXT("Initial hitscan reaches wall"), FirstHit.GetActor() == Wall);

	const auto Pitch = [&]() { return FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch); };
	const auto CheckPitch = [&](const TCHAR* Label, double Expected)
	{
		TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Pitch(), Expected), FMath::IsNearlyEqual(Pitch(), Expected, 0.01));
	};

	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	Player->Tick(0.05f);
	CheckPitch(TEXT("Recoil raises actual aim during rise time"), 1.5);
	Player->Tick(0.05f);
	CheckPitch(TEXT("First shot reaches per-shot cap"), 3.0);
	Player->Tick(1.0f);
	CheckPitch(TEXT("Aim remains raised after former return time"), 3.0);

	const FHitResult SecondHit = Player->TraceHitscanShot(FGameplayTag(), FGameplayTag(), 2000.0f, false, false);
	TestTrue(TEXT("Next hitscan hits higher on wall"), SecondHit.GetActor() == Wall && SecondHit.ImpactPoint.Z > FirstHit.ImpactPoint.Z + 40.0);
	FVector EyeLocation;
	FRotator EyeRotation;
	Player->GetActorEyesViewPoint(EyeLocation, EyeRotation);
	TestTrue(TEXT("Shared projectile aim ray includes recoil"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(EyeRotation.Pitch), 3.0, 0.01));
	FMinimalViewInfo CameraView;
	Player->CalcCamera(0.01f, CameraView);
	TestTrue(TEXT("Camera and attack aim have the same pitch"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(CameraView.Rotation.Pitch), 3.0, 0.01));

	// 반동 상승이 끝나기 전에 다음 발을 발사해도 미적용 각도 보존
	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	Player->Tick(0.05f);
	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	Player->Tick(0.1f);
	CheckPitch(TEXT("Three shots accumulate beyond old total cap"), 9.0);
	Controller->SetControlRotation(FRotator(2.0, 0.0, 0.0));
	Player->Tick(1.0f);
	CheckPitch(TEXT("Manual aim correction remains applied"), 2.0);

	Player->StartSecondaryAction();
	if (!TestTrue(TEXT("Actual secondary input enables aiming"), Player->IsAiming())) return false;
	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	Player->Tick(0.1f);
	CheckPitch(TEXT("Aimed shot applies reduced 1.5 degree kick"), 3.5);
	Player->StopSecondaryAction();
	Player->Tick(1.0f);
	CheckPitch(TEXT("Releasing aim does not restore pitch"), 3.5);

	if (!TestNotNull(TEXT("Camera pitch limits available"), Controller->PlayerCameraManager.Get())) return false;
	Controller->SetControlRotation(FRotator(88.0, 0.0, 0.0));
	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	Player->Tick(0.1f);
	TestTrue(TEXT("Recoil respects upper view limit without wrapping"), Pitch() >= 88.0 && Pitch() <= Controller->PlayerCameraManager->ViewPitchMax + 0.01);

	// 사망 시 남은 반동이 후속 프레임으로 전달되지 않는지 확인
	Controller->SetControlRotation(FRotator::ZeroRotator);
	Player->StartCameraRecoil(2.0f, 0.1f, 0.2f);
	DeadProperty->SetPropertyValue_InContainer(Player, true);
	Player->Tick(0.05f);
	DeadProperty->SetPropertyValue_InContainer(Player, false);
	Player->Tick(1.0f);
	CheckPitch(TEXT("Death clears queued recoil"), 0.0);
	return true;
}

#endif
