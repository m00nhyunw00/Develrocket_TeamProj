#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/TBGameplayAbility_DashAttack.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Player/TBAmanai.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBMeleeTraceComponent.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBDashKillCooldownTest, "Develrocket.Combat.Dash.KillCooldownReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBDashKillCooldownTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBAmanai>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_Amanai.BP_Amanai_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_TBPlayerState_Amanai.BP_TBPlayerState_Amanai_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Amanai.DA_Amanai"));
	if (!TestTrue(TEXT("Real Amanai gameplay assets are available"), PlayerClass && StateClass && ClassData)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated dash damage world"), World)) return false;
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
	World->InitializeActorsForPlay(FURL());
	UAbilitySystemGlobals::Get().GetGameplayCueManager()->InitializeRuntimeObjectLibrary();
	FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(PlayerClass, TEXT("AbilitySystemComponent"));
	if (!TestNotNull(TEXT("Character ASC property"), ASCProperty)) return false;

	// 실제 BP와 DA를 사용하며 소유권·사망 이벤트를 격리 월드에 연결
	const auto SpawnPlayer = [&](float X, UTBAbilitySystemComponent*& OutASC) -> ATBAmanai*
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.ObjectFlags |= RF_Transient;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATBAmanai* Player = World->SpawnActor<ATBAmanai>(PlayerClass, FVector(X, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
		ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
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
		State->SetSelectedClassData(ClassData);
		State->InitializeGameplayData();
		State->InitializeDeathEvents();
		OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetMaxBloodAttribute(), 10000.0f);
		OutASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 10000.0f);
		return State->IsGameplayDataInitialized() ? Player : nullptr;
	};
	UTBAbilitySystemComponent* AttackerASC = nullptr;
	UTBAbilitySystemComponent* VictimASC = nullptr;
	ATBAmanai* Attacker = SpawnPlayer(0.0f, AttackerASC);
	ATBAmanai* Victim = SpawnPlayer(200.0f, VictimASC);
	if (!TestTrue(TEXT("Attacker and victim have initialized gameplay data"), Attacker && Victim)) return false;
	const ATBPlayerState* AttackerState = Attacker->GetPlayerState<ATBPlayerState>();

	FGameplayAbilitySpecHandle DashSpecHandle;
	UTBGameplayAbility_DashAttack* Dash = nullptr;
	for (const FGameplayAbilitySpec& Spec : AttackerASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->IsA<UTBGameplayAbility_DashAttack>())
		{
			DashSpecHandle = Spec.Handle;
			Dash = Cast<UTBGameplayAbility_DashAttack>(Spec.GetPrimaryInstance());
			break;
		}
	}
	if (!TestTrue(TEXT("DA grants an instanced dash ability"), DashSpecHandle.IsValid() && Dash)) return false;
	const FBoolProperty* ResetProperty = FindFProperty<FBoolProperty>(Dash->GetClass(), TEXT("bResetCooldownOnKill"));
	const FFloatProperty* DamageProperty = FindFProperty<FFloatProperty>(Dash->GetClass(), TEXT("CurrentAttackDamage"));
	if (!TestTrue(TEXT("Dash exposes reset option and committed damage"), ResetProperty && DamageProperty)) return false;
	// 에셋 기본값은 수정하지 않고 테스트 인스턴스의 옵션만 변경
	ResetProperty->SetPropertyValue_InContainer(Dash, true);
	UTBMeleeTraceComponent* Trace = Attacker->GetMeleeTraceComponent();
	if (!TestNotNull(TEXT("Actual melee trace component"), Trace)) return false;
	const auto Cooldowns = [&]()
	{
		// 쿨타임은 GE의 에셋 태그가 아닌 소유자에게 부여한 태그로 조회
		const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAllOwningTags(FGameplayTagContainer(TBGameplayTags::Cooldown_Mobility));
		return AttackerASC->GetActiveEffects(Query);
	};
	const auto ActivateDash = [&]() -> FActiveGameplayEffectHandle
	{
		if (!TestTrue(TEXT("Dash activates"), AttackerASC->TryActivateAbility(DashSpecHandle))) return FActiveGameplayEffectHandle();
		if (!TestTrue(TEXT("Dash stays active with hit delegate bound"), Dash->IsActive() && Trace->OnImpact.IsBound())) return FActiveGameplayEffectHandle();
		const TArray<FActiveGameplayEffectHandle> Handles = Cooldowns();
		if (!TestEqual(TEXT("Activation applies one mobility cooldown"), Handles.Num(), 1)) return FActiveGameplayEffectHandle();
		return Handles[0];
	};
	const auto MakeImpact = [](ATBAmanai* Target)
	{
		FTBMeleeHitData Impact;
		Impact.HitResult = FHitResult(Target, Target->GetCapsuleComponent(), Target->GetActorLocation(), FVector::ForwardVector);
		Impact.SlashDirection = FVector::RightVector;
		return Impact;
	};
	const auto HasEffect = [&](FActiveGameplayEffectHandle Handle)
	{
		return AttackerASC->GetActiveGameplayEffect(Handle) != nullptr;
	};

	const FActiveGameplayEffectHandle FirstCooldown = ActivateDash();
	if (!FirstCooldown.IsValid()) return false;
	const float Damage = DamageProperty->GetPropertyValue_InContainer(Dash);
	if (!TestTrue(TEXT("Dash commits positive damage from DA"), Damage > 0.0f)) return false;
	const FTBMeleeHitData FirstImpact = MakeImpact(Victim);
	VictimASC->AddLooseGameplayTag(TBGameplayTags::State_Invulnerable);
	Trace->OnImpact.Broadcast(FirstImpact);
	TestEqual(TEXT("Invulnerable target takes no damage"), VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()), 10000.0f);
	TestEqual(TEXT("Invulnerable hit grants no power"), AttackerState->GetPowerPoints(), 0.0f);
	TestTrue(TEXT("Invulnerable hit keeps cooldown"), HasEffect(FirstCooldown));
	VictimASC->RemoveLooseGameplayTag(TBGameplayTags::State_Invulnerable);
	Trace->OnImpact.Broadcast(FirstImpact);
	TestTrue(TEXT("Nonlethal dash hit applies real damage"), VictimASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()) < 10000.0f);
	const float NonlethalHitPower = AttackerState->GetPowerPoints();
	TestTrue(TEXT("Nonlethal damage grants power"), NonlethalHitPower > 0.0f);
	TestTrue(TEXT("Nonlethal dash hit keeps cooldown"), HasEffect(FirstCooldown));

	// 동일 태그·동일 GE라도 별도 적용한 효과 핸들은 제거하지 않아야 함
	UGameplayEffect* CooldownGE = Dash->GetCooldownGameplayEffect();
	if (!TestNotNull(TEXT("Configured dash cooldown effect"), CooldownGE)) return false;
	const FGameplayEffectSpec ExtraSpec(CooldownGE, AttackerASC->MakeEffectContext(), 1.0f);
	const FActiveGameplayEffectHandle UnrelatedCooldown = AttackerASC->ApplyGameplayEffectSpecToSelf(ExtraSpec);
	if (!TestTrue(TEXT("Separate same-tag cooldown has its own active handle"), UnrelatedCooldown.IsValid() && UnrelatedCooldown != FirstCooldown && HasEffect(UnrelatedCooldown))) return false;
	VictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	Trace->OnImpact.Broadcast(FirstImpact);
	TestTrue(TEXT("Direct dash damage grants real death state"), VictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	TestEqual(TEXT("Lethal damage grants the same power as nonlethal damage"), AttackerState->GetPowerPoints(), NonlethalHitPower * 2.0f);
	TestFalse(TEXT("Direct lethal dash hit removes this activation cooldown"), HasEffect(FirstCooldown));
	TestTrue(TEXT("Direct kill preserves unrelated same-tag cooldown"), HasEffect(UnrelatedCooldown));
	TestTrue(TEXT("Cooldown reset does not terminate current dash"), Dash->IsActive());
	UTBAbilitySystemComponent* SecondVictimASC = nullptr;
	ATBAmanai* SecondVictim = SpawnPlayer(400.0f, SecondVictimASC);
	if (!TestNotNull(TEXT("Second target for the same dash"), SecondVictim)) return false;
	SecondVictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	Trace->OnImpact.Broadcast(MakeImpact(SecondVictim));
	TestTrue(TEXT("Same dash can kill another target"), SecondVictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	TestTrue(TEXT("Second kill cannot remove unrelated cooldown"), HasEffect(UnrelatedCooldown));
	AttackerASC->CancelAbilityHandle(DashSpecHandle);
	TestTrue(TEXT("Ending dash preserves unrelated cooldown"), HasEffect(UnrelatedCooldown));
	AttackerASC->RemoveActiveGameplayEffect(UnrelatedCooldown);

	const FActiveGameplayEffectHandle SecondCooldown = ActivateDash();
	if (!SecondCooldown.IsValid()) return false;
	UTBAbilitySystemComponent* OtherAttackerASC = nullptr;
	UTBAbilitySystemComponent* OtherVictimASC = nullptr;
	ATBAmanai* OtherAttacker = SpawnPlayer(600.0f, OtherAttackerASC);
	ATBAmanai* OtherVictim = SpawnPlayer(800.0f, OtherVictimASC);
	if (!TestTrue(TEXT("Other attacker and victim are ready"), OtherAttacker && OtherVictim)) return false;
	OtherVictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	TestTrue(TEXT("Other actor applies lethal damage"), OtherAttacker->ApplyMeleeDamage(MakeImpact(OtherVictim).HitResult, Damage));
	TestTrue(TEXT("Other actor actually kills target"), OtherVictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	TestTrue(TEXT("Another actor's kill does not reset dash cooldown"), HasEffect(SecondCooldown));
	Trace->OnImpact.Broadcast(FirstImpact);
	TestTrue(TEXT("Hitting an already dead target keeps cooldown"), HasEffect(SecondCooldown));
	AttackerASC->CancelAbilityHandle(DashSpecHandle);
	TestTrue(TEXT("Ending nonlethal dash keeps its cooldown"), HasEffect(SecondCooldown));
	AttackerASC->RemoveActiveGameplayEffect(SecondCooldown);

	ResetProperty->SetPropertyValue_InContainer(Dash, false);
	const FActiveGameplayEffectHandle DisabledCooldown = ActivateDash();
	if (!DisabledCooldown.IsValid()) return false;
	UTBAbilitySystemComponent* DisabledVictimASC = nullptr;
	ATBAmanai* DisabledVictim = SpawnPlayer(1000.0f, DisabledVictimASC);
	if (!TestNotNull(TEXT("Option-off target"), DisabledVictim)) return false;
	DisabledVictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	Trace->OnImpact.Broadcast(MakeImpact(DisabledVictim));
	TestTrue(TEXT("Option-off dash still kills target"), DisabledVictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	TestTrue(TEXT("Disabled reset option preserves cooldown after kill"), HasEffect(DisabledCooldown));
	AttackerASC->CancelAbilityHandle(DashSpecHandle);
	AttackerASC->RemoveActiveGameplayEffect(DisabledCooldown);

	ResetProperty->SetPropertyValue_InContainer(Dash, true);
	const FActiveGameplayEffectHandle RepeatCooldown = ActivateDash();
	if (!RepeatCooldown.IsValid()) return false;
	UTBAbilitySystemComponent* RepeatVictimASC = nullptr;
	ATBAmanai* RepeatVictim = SpawnPlayer(1200.0f, RepeatVictimASC);
	if (!TestNotNull(TEXT("Repeated activation target"), RepeatVictim)) return false;
	RepeatVictimASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	Trace->OnImpact.Broadcast(MakeImpact(RepeatVictim));
	TestTrue(TEXT("Repeated activation kills target"), RepeatVictimASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));
	TestFalse(TEXT("Repeated activation tracks and resets its new cooldown"), HasEffect(RepeatCooldown));
	TestFalse(TEXT("Mobility cooldown tag clears when no effect remains"), AttackerASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Mobility));
	AttackerASC->CancelAbilityHandle(DashSpecHandle);
	return true;
}

#endif
