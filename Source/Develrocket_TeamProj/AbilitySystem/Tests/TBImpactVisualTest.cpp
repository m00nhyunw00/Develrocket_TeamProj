#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/GameplayCues/TBGameplayCue_BulletImpact.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_SlashImpact.h"
#include "AbilitySystem/GameplayCues/TBImpactEffectContext.h"
#include "AbilitySystemGlobals.h"
#include "Components/DecalComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBImpactContextTest, "Develrocket.Combat.Impact.ContextSerialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBImpactContextTest::RunTest(const FString& Parameters)
{
	UAbilitySystemGlobals::Get().InitGlobalData();
	FTBImpactEffectContext* Context = new FTBImpactEffectContext();
	Context->SlashDirection = FVector(0.0, 3.0, 4.0).GetSafeNormal();
	FHitResult Hit;
	Hit.bBlockingHit = true;
	Hit.Location = Hit.ImpactPoint = FVector(12.0, 34.0, 56.0);
	Hit.Normal = Hit.ImpactNormal = FVector::ForwardVector;
	Hit.TraceStart = FVector(10.0, 20.0, 30.0);
	Hit.TraceEnd = FVector(10.0, 20.0, 130.0);
	Hit.BoneName = TEXT("spine_03");
	Context->AddHitResult(Hit, true);
	FGameplayEffectContextHandle Original(Context);

	FGameplayEffectContextHandle Copy = Original.Duplicate();
	if (!TestTrue(TEXT("Duplicate preserves the derived context type"), Copy.IsValid() && Copy.Get()->GetScriptStruct() == FTBImpactEffectContext::StaticStruct())
		|| !TestNotNull(TEXT("Duplicate contains the hit"), Copy.GetHitResult())) return false;
	TestTrue(TEXT("Duplicate owns an independent hit result"), Copy.GetHitResult() != Original.GetHitResult());
	Context->GetHitResult()->ImpactPoint = FVector(200.0, 0.0, 0.0);
	TestTrue(TEXT("Changing the source hit does not change the duplicate"), Copy.GetHitResult()->ImpactPoint.Equals(Hit.ImpactPoint));

	// 실제 NetSerialize 경로를 사용하되 UObject 네트워크 매핑과 세션 전송은 제외
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	FObjectAndNameAsStringProxyArchive WriteArchive(Writer, false);
	bool bWriteSuccess = false;
	TestTrue(TEXT("Context handle serializes"), Copy.NetSerialize(WriteArchive, nullptr, bWriteSuccess));
	if (!TestTrue(TEXT("Context serialization succeeds"), bWriteSuccess && !WriteArchive.IsError())) return false;

	FMemoryReader Reader(Bytes);
	FObjectAndNameAsStringProxyArchive ReadArchive(Reader, false);
	FGameplayEffectContextHandle Restored;
	bool bReadSuccess = false;
	TestTrue(TEXT("Context handle deserializes"), Restored.NetSerialize(ReadArchive, nullptr, bReadSuccess));
	if (!TestTrue(TEXT("Context deserialization succeeds"), bReadSuccess && !ReadArchive.IsError())
		|| !TestTrue(TEXT("Wire data recreates the derived context"), Restored.IsValid() && Restored.Get()->GetScriptStruct() == FTBImpactEffectContext::StaticStruct())
		|| !TestNotNull(TEXT("Wire data retains the hit result"), Restored.GetHitResult())) return false;

	const FTBImpactEffectContext* RestoredImpact = static_cast<const FTBImpactEffectContext*>(Restored.Get());
	TestTrue(TEXT("Quantized slash direction survives serialization"), FVector(RestoredImpact->SlashDirection).Equals(FVector(Context->SlashDirection), 0.001));
	TestTrue(TEXT("Impact position survives serialization"), Restored.GetHitResult()->ImpactPoint.Equals(Hit.ImpactPoint, 0.01));
	TestTrue(TEXT("Surface normal survives serialization"), Restored.GetHitResult()->ImpactNormal.Equals(Hit.ImpactNormal, 0.001));
	TestEqual(TEXT("Hit bone survives serialization"), Restored.GetHitResult()->BoneName, Hit.BoneName);
	TestTrue(TEXT("Blade-axis trace remains distinct from the slash direction"), Restored.GetHitResult()->TraceEnd.Equals(Hit.TraceEnd, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSlashOrientationTest, "Develrocket.Combat.Impact.SlashOrientation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSlashOrientationTest::RunTest(const FString& Parameters)
{
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Assets/Particles/Materials/MI_BloodImpact_World.MI_BloodImpact_World"));
	if (!TestNotNull(TEXT("Existing impact decal material"), Material)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated impact world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	AActor* Target = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Impact target"), Target)) return false;

	// 테스트 전용 Cue 인스턴스만 설정하며 BP와 CDO는 변경하지 않음
	UTBGameplayCue_SlashImpact* Cue = NewObject<UTBGameplayCue_SlashImpact>(World);
	FObjectPropertyBase* MaterialProperty = FindFProperty<FObjectPropertyBase>(Cue->GetClass(), TEXT("DecalMaterial"));
	if (!TestNotNull(TEXT("Shared decal material property"), MaterialProperty)) return false;
	MaterialProperty->SetObjectPropertyValue_InContainer(Cue, Material);
	TestTrue(TEXT("Impact accepts a one-shot event"), Cue->HandlesEvent(EGameplayCueEvent::Executed));
	TestFalse(TEXT("Impact does not bind its lifetime to ability removal"), Cue->HandlesEvent(EGameplayCueEvent::Removed));

	const FVector Directions[] = {FVector::RightVector, FVector::UpVector, FVector(1.0, 2.0, 2.0).GetSafeNormal(), FVector::ForwardVector};
	const FVector ExpectedTangents[] = {FVector::RightVector, FVector::UpVector, FVector(0.0, 1.0, 1.0).GetSafeNormal(), FVector::ZeroVector};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Directions); ++Index)
	{
		FTBImpactEffectContext* Context = new FTBImpactEffectContext();
		Context->SlashDirection = Directions[Index];
		FHitResult Hit;
		Hit.TraceStart = FVector::ZeroVector;
		Hit.TraceEnd = FVector(500.0, 0.0, 0.0);
		Context->AddHitResult(Hit, true);
		FGameplayCueParameters CueParameters;
		CueParameters.EffectContext = FGameplayEffectContextHandle(Context);
		CueParameters.Location = FVector(25.0, 50.0, 75.0);
		CueParameters.Normal = FVector::ForwardVector;
		TestTrue(FString::Printf(TEXT("Slash %d creates its decal"), Index), Cue->OnExecute_Implementation(Target, CueParameters));

		TInlineComponentArray<UDecalComponent*> Decals(World->GetWorldSettings());
		if (!TestEqual(TEXT("Exactly one decal per impact"), Decals.Num(), 1)) return false;
		UDecalComponent* Decal = Decals[0];
		const FQuat Rotation = Decal->GetComponentQuat();
		TestTrue(TEXT("Decal projects into the surface"), Rotation.GetAxisX().Equals(-FVector::ForwardVector, 0.001));
		TestTrue(TEXT("Decal remains just outside the contact point"), Decal->GetComponentLocation().Equals(FVector(25.5, 50.0, 75.0), 0.001));
		if (!ExpectedTangents[Index].IsNearlyZero())
		{
			TestTrue(FString::Printf(TEXT("Slash %d follows the projected cut direction"), Index), Rotation.GetAxisY().Equals(ExpectedTangents[Index], 0.001));
		}
		else
		{
			TestTrue(TEXT("A head-on cut gets a finite surface tangent"), !Rotation.ContainsNaN() && FMath::IsNearlyZero(Rotation.GetAxisY().X, 0.001));
		}
		TestTrue(TEXT("Impact decals retain the shared cleanup tag"), Decal->ComponentHasTag(TEXT("TB.HitImpactDecal")));
		TestFalse(TEXT("Fading an impact does not destroy the victim"), Decal->bDestroyOwnerAfterFade);
		TestEqual(TEXT("Impact retains its own hold duration"), Decal->GetFadeStartDelay(), 8.0f);
		TestEqual(TEXT("Impact retains its own fade duration"), Decal->GetFadeDuration(), 1.0f);
		Decal->DestroyComponent();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBBulletCompatibilityTest, "Develrocket.Combat.Impact.BulletCompatibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBBulletCompatibilityTest::RunTest(const FString& Parameters)
{
	const TCHAR* AssetNames[] = {TEXT("GCN_Impact_Blood_World"), TEXT("GCN_Impact_Blood_Flesh_Red"), TEXT("GCN_Impact_Blood_Flesh_Green")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(AssetNames); ++Index)
	{
		const FString Path = FString::Printf(TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/%s.%s_C"), AssetNames[Index], AssetNames[Index]);
		UClass* Class = LoadClass<UTBGameplayCue_BulletImpact>(nullptr, *Path);
		if (!TestNotNull(FString::Printf(TEXT("Existing BP %s loads as BulletImpact"), AssetNames[Index]), Class)) return false;
		const UObject* Defaults = Class->GetDefaultObject();
		const auto ObjectPath = [Defaults](const TCHAR* Name)
		{
			const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Defaults->GetClass(), Name);
			UObject* Value = Property ? Property->GetObjectPropertyValue_InContainer(Defaults) : nullptr;
			return Value ? Value->GetPathName() : FString();
		};
		TestEqual(TEXT("Existing bullet particle is preserved"), ObjectPath(TEXT("BulletImpactSystem")), FString(TEXT("/Game/_Assets/Particles/NS_BulletHit_Bullet.NS_BulletHit_Bullet")));
		TestEqual(TEXT("Existing target blood particle is preserved"), ObjectPath(TEXT("TargetBloodSystem")), Index == 0 ? FString() : FString(TEXT("/Game/_Assets/Particles/NS_BulletHit_Target.NS_BulletHit_Target")));
		TestEqual(TEXT("Existing decal material is preserved"), ObjectPath(TEXT("DecalMaterial")), Index == 0
			? FString(TEXT("/Game/_Assets/Particles/Materials/MI_BloodImpact_World.MI_BloodImpact_World"))
			: FString(TEXT("/Game/_Assets/Particles/Materials/MI_BloodImpact_Flesh.MI_BloodImpact_Flesh")));

		const FBoolProperty* AttachProperty = FindFProperty<FBoolProperty>(Class, TEXT("bAttachDecalToHitBone"));
		const FStructProperty* SizeProperty = FindFProperty<FStructProperty>(Class, TEXT("DecalSize"));
		const FStructProperty* ColorProperty = FindFProperty<FStructProperty>(Class, TEXT("TargetBloodColor"));
		if (!TestTrue(TEXT("Moved common properties remain reflected"), AttachProperty && SizeProperty && ColorProperty)) return false;
		TestEqual(TEXT("Existing bone attachment setting is preserved"), AttachProperty->GetPropertyValue_InContainer(Defaults), Index != 0);
		TestTrue(TEXT("Existing decal size is preserved"), SizeProperty->ContainerPtrToValuePtr<FVector>(Defaults)->Equals(Index == 0 ? FVector(4.0, 12.0, 12.0) : FVector(2.0, 6.0, 6.0)));
		const FLinearColor ExpectedColor = Index == 2 ? FLinearColor(0.009115f, 0.364583f, 0.009115f, 1.0f) : FLinearColor(0.4f, 0.01f, 0.01f, 1.0f);
		TestTrue(TEXT("Existing target blood color is preserved"), ColorProperty->ContainerPtrToValuePtr<FLinearColor>(Defaults)->Equals(ExpectedColor, 0.0001f));
		const UTBGameplayCue_BulletImpact* Cue = CastChecked<UTBGameplayCue_BulletImpact>(Defaults);
		const TCHAR* ExpectedTag = Index == 0 ? TEXT("GameplayCue.Impact.Blood.World") : Index == 1 ? TEXT("GameplayCue.Impact.Blood.Flesh.Red") : TEXT("GameplayCue.Impact.Blood.Flesh.Green");
		TestEqual(TEXT("Existing cue tag is preserved"), Cue->GameplayCueTag.GetTagName(), FName(ExpectedTag));
	}
	TestNull(TEXT("Slash settings do not inherit bullet-only properties"), FindFProperty<FProperty>(UTBGameplayCue_SlashImpact::StaticClass(), TEXT("BulletImpactSystem")));
	return true;
}

#endif
