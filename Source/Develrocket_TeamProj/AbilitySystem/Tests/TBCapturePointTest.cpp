#if WITH_DEV_AUTOMATION_TESTS

#include "Character/Player/TBPlayer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/TBCapturePoint.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PCG/CityChargePropBreakVisual.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBCapturePointTest, "Develrocket.Objective.CapturePoint.Occupancy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBCapturePointTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	const uint64 SavedFrameCounter = GFrameCounter;
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = SavedFrameCounter;
	};
	World->InitializeActorsForPlay(FURL());

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* PointClass = LoadClass<ATBCapturePoint>(nullptr,
		TEXT("/Game/_Game/Blueprints/PCG/PCGData/BP_CapturePoint.BP_CapturePoint_C"));
	if (!TestNotNull(TEXT("Capture point Blueprint"), PointClass)) return false;
	ATBCapturePoint* Point = World->SpawnActor<ATBCapturePoint>(PointClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	constexpr double GroundHeight = -230.0;
	AStaticMeshActor* Ground = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, GroundHeight - 50.0), FRotator::ZeroRotator, Spawn);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestTrue(TEXT("Lower ground and its mesh exist"), Ground && Cube)) return false;
	UStaticMeshComponent* GroundMesh = Ground->GetStaticMeshComponent();
	GroundMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	GroundMesh->SetWorldScale3D(FVector(20.0, 20.0, 1.0));
	GroundMesh->SetStaticMesh(Cube);
	const FVector Outside(1200.0, 0.0, 0.0);
	ATBPlayer* First = World->SpawnActor<ATBPlayer>(Outside, FRotator::ZeroRotator, Spawn);
	ATBPlayer* Second = World->SpawnActor<ATBPlayer>(Outside, FRotator::ZeroRotator, Spawn);
	APlayerController* FirstController = World->SpawnActor<APlayerController>(Spawn);
	APlayerController* SecondController = World->SpawnActor<APlayerController>(Spawn);
	if (!TestTrue(TEXT("Point, players and controllers spawned"), Point && First && Second && FirstController && SecondController)) return false;
	FirstController->Possess(First);
	SecondController->Possess(Second);
	ATBPlayerState* FirstState = World->SpawnActor<ATBPlayerState>(Spawn);
	ATBPlayerState* SecondState = World->SpawnActor<ATBPlayerState>(Spawn);
	if (!TestTrue(TEXT("Player states spawned"), FirstState && SecondState)) return false;
	First->SetPlayerState(FirstState);
	Second->SetPlayerState(SecondState);
	if (!TestTrue(TEXT("Both pawns are live and player-controlled"),
		FirstController->GetPawn() == First && SecondController->GetPawn() == Second && !First->IsDead() && !Second->IsDead())) return false;

	UStaticMeshComponent* Mesh = Point->FindComponentByClass<UStaticMeshComponent>();
	UInstancedStaticMeshComponent* Bolt = Point->FindComponentByClass<UInstancedStaticMeshComponent>();
	if (!TestTrue(TEXT("Point mesh and lightning visual exist"), Mesh && Bolt && Mesh != Bolt && Bolt->GetStaticMesh() && Bolt->GetMaterial(0))) return false;

	Point->DispatchBeginPlay();
	TestFalse(TEXT("Player outside capture radius is not protected"), Point->IsPlayerInRange(*First));
	First->SetActorLocation(FVector(900.0, 0.0, 0.0));
	TestTrue(TEXT("Player inside capture radius is protected"), Point->IsPlayerInRange(*First));
	First->SetActorLocation(Outside);
	const FVector BaseScale = Mesh->GetRelativeScale3D();
	const auto Advance = [&](int32 Steps = 1)
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_TimeOnly, 0.12f);
			World->GetTimerManager().Tick(0.12f);
			if (IsValid(Point)) Point->Tick(0.12f);
		}
	};

	Advance();
	TestFalse(TEXT("Empty point has no lightning"), Bolt->IsVisible());
	TestEqual(TEXT("Empty point keeps its original scale"), Mesh->GetRelativeScale3D(), BaseScale);

	First->SetActorLocation(FVector(190.0, 0.0, 0.0));
	Advance();
	TestTrue(TEXT("One player produces lightning without resizing the point"), Bolt->IsVisible() && Mesh->GetRelativeScale3D() == BaseScale);
	const int32 SegmentCount = Bolt->GetInstanceCount();
	TestTrue(TEXT("Lightning has multiple segments"), SegmentCount > 1);
	FTransform LastSegment;
	Bolt->GetInstanceTransform(SegmentCount - 1, LastSegment, true);

	First->SetActorLocation(FVector(280.0, 0.0, 0.0));
	Advance();
	FTransform MovedSegment;
	Bolt->GetInstanceTransform(SegmentCount - 1, MovedSegment, true);
	TestTrue(TEXT("Lightning follows the moving player"), MovedSegment.GetLocation().X > LastSegment.GetLocation().X + 45.0);
	Advance(38);

	Second->SetActorLocation(FVector(-190.0, 0.0, 0.0));
	Advance();
	TestTrue(TEXT("Two players suppress lightning without resizing the point"), !Bolt->IsVisible() && Mesh->GetRelativeScale3D() == BaseScale);

	First->SetActorLocation(Outside);
	Advance();
	TestTrue(TEXT("Removing one player restores the single-player lightning"), Bolt->IsVisible());

	Second->SetActorLocation(Outside);
	Advance();
	TestFalse(TEXT("Leaving the zone clears lightning"), Bolt->IsVisible());
	TestEqual(TEXT("Leaving the zone keeps the original scale"), Mesh->GetRelativeScale3D(), BaseScale);

	First->SetActorLocation(FVector(190.0, 0.0, 0.0));
	Advance(38);
	if (!TestTrue(TEXT("The previous capture time was cleared"), IsValid(Point) && Mesh->IsVisible() && Bolt->IsVisible())) return false;
	TestEqual(TEXT("No score while capturing"), FirstState->GetMatchStats().MatchScore, 0);
	const FTransform OriginalTransform = Mesh->GetComponentTransform();
	for (int32 Step = 0; Step < 40 && IsValid(Point) && Mesh->IsVisible(); ++Step) Advance();
	if (!TestTrue(TEXT("Capture breaks the point and stops lightning"), IsValid(Point) && !Mesh->IsVisible() && !Bolt->IsVisible())) return false;
	TActorIterator<ACityChargePropBreakVisual> Debris(World);
	if (!TestTrue(TEXT("The point spawns a break visual"), bool(Debris))) return false;
	TInlineComponentArray<UStaticMeshComponent*> Fragments;
	Debris->GetComponents(Fragments);
	TestTrue(TEXT("The assembled mesh is replaced by visible debris"), Fragments.Num() >= 3);
	UStaticMeshComponent* const* Base = Fragments.FindByPredicate([](const UStaticMeshComponent* Fragment)
	{
		return Fragment->GetStaticMesh()->GetFName() == TEXT("SM_CaptureFragment_Plinth");
	});
	if (!TestTrue(TEXT("The base starts visible at its original transform"),
		Base && (*Base)->IsVisible() && (*Base)->GetComponentTransform().Equals(OriginalTransform))) return false;
	TestEqual(TEXT("The break starts before score is granted"), FirstState->GetMatchStats().MatchScore, 0);
	Debris->Tick(2.0f);
	TestTrue(TEXT("The base stays fixed after the fragments land"),
		(*Base)->IsVisible() && (*Base)->GetComponentTransform().Equals(OriginalTransform));
	for (const UStaticMeshComponent* Fragment : Fragments)
	{
		if (Fragment == *Base) continue;
		const FBox WorldBounds = Fragment->GetStaticMesh()->GetBoundingBox().TransformBy(Fragment->GetComponentTransform());
		TestTrue(TEXT("Flying debris lands on the lower WorldDynamic ground"),
			Fragment->IsVisible() && FMath::IsNearlyEqual(WorldBounds.Min.Z, GroundHeight, 1.0));
	}
	Advance(12);
	TestEqual(TEXT("The capturing player receives the score"), FirstState->GetMatchStats().MatchScore, 150);
	TestEqual(TEXT("The contesting player receives no score"), SecondState->GetMatchStats().MatchScore, 0);
	TestTrue(TEXT("The point is removed while the base and settled debris remain"), !IsValid(Point) && IsValid(*Base));
	Advance(90);
	TestTrue(TEXT("The base and debris are removed together"), !TActorIterator<ACityChargePropBreakVisual>(World));
	TestEqual(TEXT("The score is only awarded once"), FirstState->GetMatchStats().MatchScore, 150);
	return true;
}

#endif
