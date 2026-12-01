#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/TBGameplayAbility_Melee.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_SlashImpact.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_AmanaiAttackVisual.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Player/TBAmanai.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBMeleeTraceComponent.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "Projectiles/TBProjectile.h"
#include "TBGameplayTags.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSlashDirectionTest, "Develrocket.Combat.Impact.MeleeDirection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSlashDirectionTest::RunTest(const FString& Parameters)
{
	const FVector Translation = UTBMeleeTraceComponent::CalculateSlashDirection(FVector(75.0, 10.0, 0.0), FVector::ZeroVector, FVector(100.0, 0.0, 0.0), FVector(0.0, 10.0, 0.0), FVector(100.0, 10.0, 0.0));
	TestTrue(TEXT("A sideways slash uses blade motion rather than the blade axis"), Translation.Equals(FVector::RightVector, 0.001));
	const FVector Rotation = UTBMeleeTraceComponent::CalculateSlashDirection(FVector(0.0, 100.0, 0.0), FVector::ZeroVector, FVector(100.0, 0.0, 0.0), FVector::ZeroVector, FVector(0.0, 100.0, 0.0));
	TestTrue(TEXT("A rotating blade uses the movement of its contact point"), Rotation.Equals(FVector(-1.0, 1.0, 0.0).GetSafeNormal(), 0.001));
	const FVector Dash = UTBMeleeTraceComponent::CalculateSlashDirection(FVector(50.0, 60.0, 0.0), FVector::ZeroVector, FVector(0.0, 100.0, 0.0), FVector(50.0, 0.0, 0.0), FVector(50.0, 100.0, 0.0));
	TestTrue(TEXT("World-space movement contributes to a dash slash"), Dash.Equals(FVector::ForwardVector, 0.001));
	const FVector Stationary = UTBMeleeTraceComponent::CalculateSlashDirection(FVector(0.0, 50.0, 0.0), FVector::ZeroVector, FVector(0.0, 100.0, 0.0), FVector::ZeroVector, FVector(0.0, 100.0, 0.0));
	TestTrue(TEXT("A first or stationary pose has a stable fallback"), Stationary.Equals(FVector::RightVector, 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSlashHitPipelineTest, "Develrocket.Combat.Impact.MeleeHitPipeline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBSlashHitPipelineTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBAmanai>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_Amanai.BP_Amanai_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_TBPlayerState_Amanai.BP_TBPlayerState_Amanai_C"));
	UClass* CueClass = LoadClass<UTBGameplayCue_SlashImpact>(nullptr, TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/GCN_Impact_Slash_Flesh_Red.GCN_Impact_Slash_Flesh_Red_C"));
	UClass* AttackCueClass = LoadClass<UTBGameplayCue_AmanaiAttackVisual>(nullptr, TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/GCN_AM_AttackVisual.GCN_AM_AttackVisual_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Amanai.DA_Amanai"));
	if (!TestTrue(TEXT("Real Amanai and both Cue assets are available"), PlayerClass && StateClass && CueClass && AttackCueClass && ClassData)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated slash-hit world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	TArray<TWeakObjectPtr<UTBAbilitySystemComponent>> AbilitySystems;
	ON_SCOPE_EXIT
	{
		for (const TWeakObjectPtr<UTBAbilitySystemComponent>& WeakASC : AbilitySystems)
		{
			if (UTBAbilitySystemComponent* ASC = WeakASC.Get()) ASC->CancelAllAbilities();
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	// Actor의 인터페이스·충돌 UFunction이 ProcessEvent에서 실행되는 정상 게임 월드 상태
	World->InitializeActorsForPlay(FURL());
	if (!TestTrue(TEXT("Actor script events are enabled in the test world"), World->AreActorsInitialized())) return false;
	UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();
	FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
	if (!TestNotNull(TEXT("Character ASC property"), ASCProperty)) return false;

	// 실제 BP를 서버 로컬 Controller로 빙의하며 소유권·ASC·물리 포즈는 테스트 인스턴스만 초기화
	const auto SpawnPlayer = [&](float X, UTBAbilitySystemComponent*& OutASC) -> ATBAmanai*
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.ObjectFlags |= RF_Transient;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATBAmanai* Player = World->SpawnActor<ATBAmanai>(PlayerClass, FVector(X, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
		ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
		// ULocalPlayer가 없는 PlayerController는 GAS에서 원격 클라이언트로 분류되므로 서버 제어 Controller 사용
		AAIController* Controller = World->SpawnActor<AAIController>(AAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
		if (!Player || !State || !Controller) return nullptr;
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
		Player->GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Player->GetMesh()->RecreatePhysicsState();
		State->SetSelectedClassData(ClassData);
		State->InitializeGameplayData();
		return State->IsGameplayDataInitialized() ? Player : nullptr;
	};
	UTBAbilitySystemComponent* AttackerASC = nullptr;
	UTBAbilitySystemComponent* VictimASC = nullptr;
	ATBAmanai* Attacker = SpawnPlayer(0.0f, AttackerASC);
	ATBAmanai* Victim = SpawnPlayer(200.0f, VictimASC);
	if (!TestTrue(TEXT("Both characters have initialized gameplay data"), Attacker && Victim)) return false;
	VictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 10000.0f);
	VictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 10000.0f);

	FGameplayAbilitySpecHandle GuardHandle;
	for (const FGameplayAbilitySpec& Spec : AttackerASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(TBGameplayTags::Ability_Combat_SecondaryAction))
		{
			GuardHandle = Spec.Handle;
			break;
		}
	}
	if (!TestTrue(TEXT("Guard is granted and activates"), GuardHandle.IsValid() && AttackerASC->TryActivateAbility(GuardHandle))) return false;
	UTBGameplayAbility_Melee* Guard = Cast<UTBGameplayAbility_Melee>(AttackerASC->FindAbilitySpecFromHandle(GuardHandle)->GetPrimaryInstance());
	if (!TestTrue(TEXT("Guard remains active"), Guard && Guard->IsActive())) return false;
	const FBoolProperty* SlashEnabled = FindFProperty<FBoolProperty>(Guard->GetClass(), TEXT("bUseSlashImpact"));
	if (!TestTrue(TEXT("Guard BP opts into slash impacts"), SlashEnabled && SlashEnabled->GetPropertyValue_InContainer(Guard))) return false;
	UTBMeleeTraceComponent* Trace = Attacker->GetMeleeTraceComponent();
	if (!TestTrue(TEXT("Guard is subscribed to detailed hit events"), Trace && Trace->OnImpact.IsBound())) return false;

	const auto ImpactDecals = [Victim]()
	{
		TArray<UDecalComponent*> Results;
		TInlineComponentArray<UDecalComponent*> Components(Victim);
		for (UDecalComponent* Component : Components)
		{
			if (IsValid(Component) && Component->IsRegistered() && Component->ComponentHasTag(TEXT("TB.HitImpactDecal"))) Results.Add(Component);
		}
		return Results;
	};
	const auto ParticleCount = [World]()
	{
		int32 Count = 0;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() == World && It->IsRegistered()) ++Count;
		}
		return Count;
	};
	FTBMeleeHitData Impact;
	Impact.HitResult = FHitResult(Victim, Victim->GetCapsuleComponent(), Victim->GetMesh()->Bounds.Origin, FVector::ZeroVector);
	Impact.SegmentIndex = 0;
	Impact.SlashDirection = FVector::RightVector;
	const float BloodBefore = VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
	const int32 ParticlesBefore = ParticleCount();

	// 스윕 대신 명중 통지를 주입하여 실제 어빌리티의 피해 허용·Cue 경로 검증
	VictimASC->AddLooseGameplayTag(TBGameplayTags::State_Invulnerable);
	Trace->OnImpact.Broadcast(Impact);
	TestEqual(TEXT("Invulnerability rejects damage"), VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()), BloodBefore);
	TestEqual(TEXT("Rejected damage creates no wound decal"), ImpactDecals().Num(), 0);
	TestEqual(TEXT("Rejected damage creates no impact particles"), ParticleCount(), ParticlesBefore);
	VictimASC->RemoveLooseGameplayTag(TBGameplayTags::State_Invulnerable);
	const FFloatProperty* DamageProperty = FindFProperty<FFloatProperty>(Guard->GetClass(), TEXT("CurrentAttackDamage"));
	const FArrayProperty* AllowedProperty = FindFProperty<FArrayProperty>(Guard->GetClass(), TEXT("AllowedTargetClasses"));
	if (!TestTrue(TEXT("Attack exposes its runtime damage and allowed target classes"), DamageProperty && AllowedProperty)) return false;
	const float RuntimeDamage = DamageProperty->GetPropertyValue_InContainer(Guard);
	const TArray<TSubclassOf<AActor>>& RuntimeAllowed = *AllowedProperty->ContainerPtrToValuePtr<TArray<TSubclassOf<AActor>>>(Guard);
	ATBPlayerState* AttackerState = Attacker->GetPlayerState<ATBPlayerState>();
	ATBPlayerState* VictimState = Victim->GetPlayerState<ATBPlayerState>();
	TestTrue(TEXT("Source has its initialized PlayerState"), AttackerState && AttackerState->IsGameplayDataInitialized());
	TestTrue(TEXT("Victim has its initialized PlayerState"), VictimState && VictimState->IsGameplayDataInitialized());
	TestTrue(TEXT("Source and target ASCs are different instances"), AttackerASC != VictimASC);
	TestTrue(TEXT("Source ASC stays connected to its avatar"), AttackerASC == Attacker->GetAbilitySystemComponent() && AttackerASC->GetAvatarActor() == Attacker);
	TestTrue(TEXT("Guard actor info retains the attacking ASC and avatar"), Guard->GetCurrentActorInfo() && Guard->GetCurrentActorInfo()->AbilitySystemComponent.Get() == AttackerASC && Guard->GetCurrentActorInfo()->AvatarActor.Get() == Attacker);
	TestTrue(TEXT("Victim ASC stays connected to its avatar"), VictimASC == Victim->GetAbilitySystemComponent() && VictimASC->GetAvatarActor() == Victim);
	TestTrue(TEXT("Source PlayerState owns the expected ASC"), AttackerState && AttackerState->GetAbilitySystemComponent() == AttackerASC);
	TestTrue(TEXT("Victim PlayerState owns the expected ASC"), VictimState && VictimState->GetAbilitySystemComponent() == VictimASC);
	TestTrue(TEXT("Source still has a controller"), IsValid(Attacker->GetController()));
	TestTrue(TEXT("Both pawns have server authority"), Attacker->HasAuthority() && Victim->HasAuthority());
	TestTrue(TEXT("Victim ASC owner has server authority"), VictimASC->GetOwner() && VictimASC->GetOwner()->HasAuthority());
	TestFalse(TEXT("Source pawn is not dead"), Attacker->IsDead());
	TestFalse(TEXT("Victim pawn is not dead"), Victim->IsDead());
	TestTrue(TEXT("Hit handle refers to the actual victim"), Impact.HitResult.HasValidHitObjectHandle() && Impact.HitResult.GetActor() == Victim && Impact.HitResult.GetComponent() == Victim->GetCapsuleComponent());
	TestFalse(TEXT("Source is not action-blocked"), Attacker->IsActionBlocked());
	TestFalse(TEXT("Invulnerability was removed from victim"), VictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable));
	TestTrue(TEXT("Victim has its actual configured damage effect"), VictimState && VictimState->GetDamageEffectClass());
	TestTrue(TEXT("Actual attack hit passes shared validation"), UTBGameplayAbility_Attack::IsAllowedDamageHit(Attacker, AttackerASC, Impact.HitResult, RuntimeDamage, RuntimeAllowed, true));

	Trace->OnImpact.Broadcast(Impact);
	TestTrue(TEXT("Accepted melee hit reduces blood"), VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) < BloodBefore);
	const TArray<UDecalComponent*> Decals = ImpactDecals();
	if (!TestEqual(TEXT("Capsule hit with no normal resolves to one wound decal"), Decals.Num(), 1)) return false;
	UDecalComponent* Decal = Decals[0];
	TestEqual(TEXT("Wound attaches to the actual victim mesh"), Decal->GetAttachParent(), static_cast<USceneComponent*>(Victim->GetMesh()));
	TestTrue(TEXT("Surface refinement finds a valid hit bone"), !Decal->GetAttachSocketName().IsNone() && Victim->GetMesh()->GetBoneIndex(Decal->GetAttachSocketName()) != INDEX_NONE);
	TestTrue(TEXT("Accepted melee hit also creates impact particles"), ParticleCount() > ParticlesBefore);
	AttackerASC->CancelAbilityHandle(GuardHandle);
	TestTrue(TEXT("Cancelling the attack preserves the already-created wound"), IsValid(Decal) && Decal->IsRegistered() && ImpactDecals().Num() == 1);

	// 실제 참격 BP의 충돌 통지를 주입하며 비행 스윕·네트워크 이동은 검사하지 않음
	UClass* ProjectileClass = LoadClass<ATBProjectile>(nullptr, TEXT("/Game/_Game/Blueprints/Projectiles/BP_SwordWave.BP_SwordWave_C"));
	if (!TestNotNull(TEXT("Sword-wave projectile BP"), ProjectileClass)) return false;
	FActorSpawnParameters ProjectileSpawn;
	ProjectileSpawn.ObjectFlags |= RF_Transient;
	ProjectileSpawn.Owner = Attacker;
	ProjectileSpawn.Instigator = Attacker;
	ProjectileSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATBProjectile* Projectile = World->SpawnActor<ATBProjectile>(ProjectileClass, FVector(-2000.0, 0.0, 100.0), FRotator(0.0, 0.0, -90.0), ProjectileSpawn);
	if (!TestNotNull(TEXT("Isolated sword-wave projectile"), Projectile)) return false;
	// 실제 BP의 새 기본값과 별개로 기존 관통·Overlap 경로의 호환성 검증
	const FBoolProperty* SeparateCollisionProperty = FindFProperty<FBoolProperty>(ProjectileClass, TEXT("bUseSeparateDamageCollision"));
	const FBoolProperty* PiercingProperty = FindFProperty<FBoolProperty>(ProjectileClass, TEXT("bPiercing"));
	if (!TestTrue(TEXT("Projectile supports legacy and separated collision modes"), SeparateCollisionProperty && PiercingProperty)) return false;
	SeparateCollisionProperty->SetPropertyValue_InContainer(Projectile, false);
	PiercingProperty->SetPropertyValue_InContainer(Projectile, true);
	Projectile->DispatchBeginPlay();
	UPrimitiveComponent* ProjectileRoot = Cast<UPrimitiveComponent>(Projectile->GetRootComponent());
	if (!TestTrue(TEXT("Projectile binds its real overlap handler"), ProjectileRoot && ProjectileRoot->OnComponentBeginOverlap.IsBound())) return false;
	const TArray<TSubclassOf<AActor>> AllowedTargets = {ATBAmanai::StaticClass()};
	if (!TestTrue(TEXT("Projectile receives independent launch damage and slash settings"), Projectile->InitializeAttackDamage(Attacker, 10.0f, AllowedTargets, false, true))
		|| !TestTrue(TEXT("Sword-wave projectile launches"), Projectile->Launch())) return false;
	TestEqual(TEXT("Sword wave keeps its piercing response"), ProjectileRoot->GetCollisionResponseToChannel(ECC_Pawn), ECR_Overlap);
	const float BloodBeforeProjectile = VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
	const FHitResult InitialOverlap;
	ProjectileRoot->OnComponentBeginOverlap.Broadcast(ProjectileRoot, Victim, Victim->GetCapsuleComponent(), INDEX_NONE, false, InitialOverlap);
	const float BloodAfterProjectile = VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute());
	TestTrue(TEXT("Initial projectile overlap applies damage"), BloodAfterProjectile < BloodBeforeProjectile);
	TestEqual(TEXT("Initial overlap without normal or bone creates its wound"), ImpactDecals().Num(), 2);
	ProjectileRoot->OnComponentBeginOverlap.Broadcast(ProjectileRoot, Victim, Victim->GetCapsuleComponent(), INDEX_NONE, false, InitialOverlap);
	TestEqual(TEXT("Repeated overlap does not damage the same target again"), VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()), BloodAfterProjectile);
	TestEqual(TEXT("Repeated overlap does not duplicate its wound"), ImpactDecals().Num(), 2);
	Projectile->Destroy();
	TestEqual(TEXT("Projectile destruction preserves completed wounds"), ImpactDecals().Num(), 2);
	return true;
}

#endif
