#if WITH_DEV_AUTOMATION_TESTS

#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBOutlineComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Rendering/TBOutlineSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBBloodPulseViewTest, "Develrocket.Combat.BloodPulse.ViewIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBBloodPulseViewTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	UTBOutlineSubsystem* Outlines = World->GetSubsystem<UTBOutlineSubsystem>();
	if (!TestNotNull(TEXT("Outline subsystem"), Outlines)) return false;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATBPlayer* FirstViewer = World->SpawnActor<ATBPlayer>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	ATBPlayer* SecondViewer = World->SpawnActor<ATBPlayer>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	ATBPlayer* FirstTarget = World->SpawnActor<ATBPlayer>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	ATBPlayer* SecondTarget = World->SpawnActor<ATBPlayer>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	if (!TestTrue(TEXT("Viewers and targets spawn"), FirstViewer && SecondViewer && FirstTarget && SecondTarget)) return false;

	UTBOutlineComponent* FirstOutline = FirstTarget->FindComponentByClass<UTBOutlineComponent>();
	UTBOutlineComponent* SecondOutline = SecondTarget->FindComponentByClass<UTBOutlineComponent>();
	if (!TestTrue(TEXT("Targets have outline components"), FirstOutline && SecondOutline)) return false;
	USkeletalMeshComponent* FirstMesh = FirstTarget->GetMesh();
	USkeletalMeshComponent* SecondMesh = SecondTarget->GetMesh();
	FirstMesh->SetCustomDepthStencilValue(42);
	FirstMesh->SetRenderCustomDepth(false);
	Outlines->SetOutline(FirstOutline, FirstMesh, FTBOutlineStyle{}, {TWeakObjectPtr<ATBPlayer>(FirstViewer)});

	TArray<FFloat16Color> Styles;
	if (!TestTrue(TEXT("Casting player receives an outline style"), Outlines->GetViewStyles(FirstViewer, Styles))) return false;
	const int32 FirstStencil = FirstMesh->CustomDepthStencilValue;
	TestTrue(TEXT("Non-casting player receives no outline"), !Outlines->GetViewStyles(SecondViewer, Styles));

	Outlines->SetOutline(SecondOutline, SecondMesh, FTBOutlineStyle{}, {TWeakObjectPtr<ATBPlayer>(SecondViewer)});
	const int32 SecondStencil = SecondMesh->CustomDepthStencilValue;
	if (!TestTrue(TEXT("Second caster receives its own outline style"), Outlines->GetViewStyles(SecondViewer, Styles))) return false;
	TestEqual(TEXT("First caster's target remains invisible to second caster"), Styles[FirstStencil].A.GetFloat(), 0.0f);
	TestEqual(TEXT("Second caster's target is drawn through walls"), Styles[SecondStencil].A.GetFloat(), -1.0f);
	if (!TestTrue(TEXT("First caster keeps its outline"), Outlines->GetViewStyles(FirstViewer, Styles))) return false;
	TestEqual(TEXT("Second caster's target remains invisible to first caster"), Styles[SecondStencil].A.GetFloat(), 0.0f);

	const TArray<TWeakObjectPtr<ATBPlayer>> CombatViewers{FirstViewer, SecondViewer};
	Outlines->SetOutline(FirstOutline, FirstMesh, FTBOutlineStyle{}, {TWeakObjectPtr<ATBPlayer>(FirstViewer)}, CombatViewers);
	if (!TestTrue(TEXT("First viewer receives the overlapping outline"), Outlines->GetViewStyles(FirstViewer, Styles))) return false;
	TestEqual(TEXT("Blood Pulse overrides combat for its caster"), Styles[FirstStencil].A.GetFloat(), -1.0f);
	if (!TestTrue(TEXT("Second viewer receives the combat outline"), Outlines->GetViewStyles(SecondViewer, Styles))) return false;
	TestEqual(TEXT("Other viewer's combat outline stays occluded"), Styles[FirstStencil].A.GetFloat(), 1.0f);

	Outlines->SetOutline(FirstOutline, FirstMesh, FTBOutlineStyle{}, {}, CombatViewers);
	if (!TestTrue(TEXT("Combat outline remains after Blood Pulse expires"), Outlines->GetViewStyles(FirstViewer, Styles))) return false;
	TestEqual(TEXT("Remaining combat outline respects occlusion"), Styles[FirstStencil].A.GetFloat(), 1.0f);

	Outlines->SetOutline(FirstOutline, FirstMesh, FTBOutlineStyle{}, {TWeakObjectPtr<ATBPlayer>(FirstViewer)}, CombatViewers);
	Outlines->ClearViewer(FirstViewer);
	TestFalse(TEXT("Clearing a viewer removes their Blood Pulse and combat outlines"), Outlines->GetViewStyles(FirstViewer, Styles));
	if (!TestTrue(TEXT("Other viewer retains their outlines"), Outlines->GetViewStyles(SecondViewer, Styles))) return false;
	TestEqual(TEXT("Shared target retains the other viewer's combat outline"), Styles[FirstStencil].A.GetFloat(), 1.0f);
	TestEqual(TEXT("Other viewer's Blood Pulse outline is unaffected"), Styles[SecondStencil].A.GetFloat(), -1.0f);

	Outlines->ClearViewer(SecondViewer);
	TestEqual(TEXT("Removal restores the original stencil"), FirstMesh->CustomDepthStencilValue, 42);
	TestFalse(TEXT("Removal restores custom depth rendering"), FirstMesh->bRenderCustomDepth != 0);
	TestFalse(TEXT("Removed target is no longer visible"), Outlines->GetViewStyles(FirstViewer, Styles));
	TestFalse(TEXT("Second viewer has no remaining outlines after clearing"), Outlines->GetViewStyles(SecondViewer, Styles));
	return true;
}

#endif
