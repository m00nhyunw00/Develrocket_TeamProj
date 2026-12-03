#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Empower.h"
#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_AttachedLoop.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Character/Player/TBBlackwood.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "GameplayEffect.h"
#include "Interface/TBHitInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TBGameplayTags.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBEmpowerToggleTest, "Develrocket.Combat.Blackwood.EmpowerToggle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBEmpowerToggleTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBBlackwood>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_Blackwood.BP_Blackwood_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Blackwood/BP_TBPlayerState_Blackwood.BP_TBPlayerState_Blackwood_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Blackwood.DA_Blackwood"));
	if (!TestTrue(TEXT("Real Blackwood BP, PlayerState and DA are available"), PlayerClass && StateClass && ClassData)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated Empower test world"), World)) return false;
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
	if (!TestTrue(TEXT("PlayerState ASC and character ASC binding are available"), ASC && ASCProperty)) return false;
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
	ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetMaxLoadedBloodAttribute(), 30.0f);
	ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetLoadedBloodAttribute(), 30.0f);
	ASC->SetNumericAttributeBase(UTBPlayerAttributeSet::GetMoveSpeedBonusAttribute(), 0.12f);

	const auto FindAbility = [&](const FGameplayTag& Tag) -> FGameplayAbilitySpec*
	{
		for (FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Tag)) return &Spec;
		}
		return nullptr;
	};
	FGameplayAbilitySpec* EmpowerSpec = FindAbility(TBGameplayTags::Ability_Combat_Skill2);
	UTBGameplayAbility_Empower* Empower = EmpowerSpec ? Cast<UTBGameplayAbility_Empower>(EmpowerSpec->GetPrimaryInstance()) : nullptr;
	if (!TestNotNull(TEXT("DA grants instanced Empower"), Empower)) return false;
	const FFloatProperty* SpeedProperty = FindFProperty<FFloatProperty>(Empower->GetClass(), TEXT("InitialSpeedBonus"));
	const FFloatProperty* ReductionProperty = FindFProperty<FFloatProperty>(Empower->GetClass(), TEXT("InitialDamageReduction"));
	const FFloatProperty* MultiplierProperty = FindFProperty<FFloatProperty>(Empower->GetClass(), TEXT("AttackDamageMultiplier"));
	if (!TestTrue(TEXT("Existing buff settings are reflected"), SpeedProperty && ReductionProperty && MultiplierProperty)) return false;
	const float SpeedBonus = SpeedProperty->GetPropertyValue_InContainer(Empower);
	const float Reduction = ReductionProperty->GetPropertyValue_InContainer(Empower);
	const float Multiplier = MultiplierProperty->GetPropertyValue_InContainer(Empower);
	const auto Blood = [&]() { return ASC->GetNumericAttribute(UTBAttributeSetBase::GetBloodAttribute()); };
	const auto Speed = [&]() { return ASC->GetNumericAttribute(UTBPlayerAttributeSet::GetMoveSpeedBonusAttribute()); };
	const auto Near = [&](const TCHAR* Label, float Actual, float Expected)
	{
		return TestTrue(FString::Printf(TEXT("%s (actual %.3f, expected %.3f)"), Label, Actual, Expected), FMath::IsNearlyEqual(Actual, Expected, 0.01f));
	};
	const auto PressE = [&]() { ASC->AbilityInputTagPressed(TBGameplayTags::Ability_Combat_Skill2); };
	const auto ClearSkillCooldown = [&]()
	{
		const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAllOwningTags(FGameplayTagContainer(TBGameplayTags::Cooldown_Skill2));
		for (const FActiveGameplayEffectHandle& Handle : ASC->GetActiveEffects(Query)) ASC->RemoveActiveGameplayEffect(Handle);
	};
	// 다른 월드와 액터는 틱하지 않고 격리 월드의 시간·타이머만 전진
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
	PressE();
	if (!TestTrue(TEXT("E activates Empower and grants state"), Empower->IsActive() && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered))) return false;
	Near(TEXT("On pays initial blood cost once"), Blood(), 90.0f);
	TestFalse(TEXT("On does not start the skill cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
	Near(TEXT("Speed bonus preserves an existing base bonus"), Speed(), 0.12f + SpeedBonus);
	Near(TEXT("Configured damage reduction applies"), Empower->GetDamageReduction(), Reduction);
	ASC->AbilityInputTagReleased(TBGameplayTags::Ability_Combat_Skill2);
	TestTrue(TEXT("Releasing E does not switch a toggle off"), Empower->IsActive());
	AdvanceTime(0.9f);
	Near(TEXT("No upkeep before the first second"), Blood(), 90.0f);
	AdvanceTime(0.2f);
	Near(TEXT("First second pays only upkeep"), Blood(), 87.0f);
	AdvanceTime(3.1f);
	Near(TEXT("Four seconds pay four upkeep charges"), Blood(), 78.0f);
	TestTrue(TEXT("Empower remains on beyond the previous finite window"), Empower->IsActive());
	TestFalse(TEXT("Active upkeep does not start a cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
	Near(TEXT("Speed does not decay over time"), Speed(), 0.12f + SpeedBonus);
	Near(TEXT("Damage reduction does not decay over time"), Empower->GetDamageReduction(), Reduction);

	const FHitResult IncomingHit(Player, Player->GetCapsuleComponent(), Player->GetActorLocation(), FVector::ForwardVector);
	const float BeforeHit = Blood();
	TestTrue(TEXT("Actual damage pipeline accepts a nonlethal hit"), ITBHitInterface::Execute_ReceiveAttackHit(Player, 10.0f, nullptr, IncomingHit));
	Near(TEXT("Incoming damage is reduced by active Empower"), Blood(), BeforeHit - 10.0f * (1.0f - Reduction));
	TestTrue(TEXT("Taking damage does not consume Empower"), Empower->IsActive());

	// 공격 GA의 실제 Commit을 통해 피해량과 강화 연출 선택 여부 확인
	FGameplayAbilitySpec* PrimarySpec = FindAbility(TBGameplayTags::Ability_Combat_PrimaryAttack);
	FGameplayAbilitySpec* MeleeSpec = FindAbility(TBGameplayTags::Ability_Combat_Melee);
	if (!TestTrue(TEXT("DA grants primary and melee abilities"), PrimarySpec && MeleeSpec)) return false;
	const auto CheckAttack = [&](FGameplayAbilitySpec& Spec, const FGameplayTag& AttackId, bool bExpectedEnhanced)
	{
		float BaseDamage = 0.0f;
		if (!Player->GetAttackDamage(AttackId, BaseDamage) || !ASC->TryActivateAbility(Spec.Handle))
		{
			AddError(FString::Printf(TEXT("Actual %s attack did not activate"), *AttackId.ToString()));
			return false;
		}
		UGameplayAbility* Attack = Spec.GetPrimaryInstance();
		const FFloatProperty* DamageProperty = Attack ? FindFProperty<FFloatProperty>(Attack->GetClass(), TEXT("CurrentAttackDamage")) : nullptr;
		const FBoolProperty* EnhancedProperty = Attack ? FindFProperty<FBoolProperty>(Attack->GetClass(), TEXT("bCurrentAttackEnhanced")) : nullptr;
		if (!TestTrue(TEXT("Attack exposes committed damage and visual selection"), DamageProperty && EnhancedProperty)) return false;
		Near(TEXT("Attack commits damage for its current mode"), DamageProperty->GetPropertyValue_InContainer(Attack), BaseDamage * (bExpectedEnhanced ? Multiplier : 1.0f));
		TestEqual(TEXT("Attack selects visuals for its current mode"), EnhancedProperty->GetPropertyValue_InContainer(Attack), bExpectedEnhanced);
		TestEqual(TEXT("Attack preserves the current Empower mode"), Empower->IsActive() && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered), bExpectedEnhanced);
		return true;
	};
	if (!CheckAttack(*PrimarySpec, TBGameplayTags::Ability_Combat_PrimaryAttack, true)) return false;
	ASC->CancelAbilityHandle(PrimarySpec->Handle);
	if (!CheckAttack(*MeleeSpec, TBGameplayTags::Ability_Combat_Melee, true)) return false;
	UGameplayAbility* ActiveMelee = MeleeSpec->GetPrimaryInstance();
	if (!TestTrue(TEXT("Melee remains active before the Off input"), ActiveMelee && ActiveMelee->IsActive())) return false;
	UGameplayEffect* CooldownGE = Empower->GetCooldownGameplayEffect();
	if (!TestNotNull(TEXT("Empower keeps its configured cooldown"), CooldownGE)) return false;
	const FActiveGameplayEffectHandle SeparateCooldown = ASC->ApplyGameplayEffectSpecToSelf(FGameplayEffectSpec(CooldownGE, ASC->MakeEffectContext(), 1.0f));
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 1.0f);
	TestFalse(TEXT("A new On would fail the cooldown"), Empower->CheckCooldown(EmpowerSpec->Handle, Empower->GetCurrentActorInfo()));
	TestFalse(TEXT("A new On would fail the blood cost"), Empower->CheckCost(EmpowerSpec->Handle, Empower->GetCurrentActorInfo()));
	PressE();
	TestFalse(TEXT("E turns off despite low blood, cooldown and active melee"), Empower->IsActive());
	TestFalse(TEXT("Off removes the Empower state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered));
	TestTrue(TEXT("Off preserves the ongoing melee ability"), ActiveMelee->IsActive());
	TestTrue(TEXT("Off preserves a separate cooldown effect"), ASC->GetActiveGameplayEffect(SeparateCooldown) != nullptr);
	Near(TEXT("Off restores speed without erasing other bonus"), Speed(), 0.12f);
	Near(TEXT("Off clears damage reduction"), Empower->GetDamageReduction(), 0.0f);
	ASC->CancelAbilityHandle(MeleeSpec->Handle);
	AdvanceTime(1.2f);
	Near(TEXT("No further upkeep is paid after Off"), Blood(), 1.0f);
	if (!CheckAttack(*PrimarySpec, TBGameplayTags::Ability_Combat_PrimaryAttack, false)) return false;
	ASC->CancelAbilityHandle(PrimarySpec->Handle);

	ClearSkillCooldown();
	// 충분한 혈액을 가진 상태에서 Off부터 정확히 재사용 대기가 시작되는지 검증
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 100.0f);
	PressE();
	if (!TestTrue(TEXT("Cooldown timing setup activates E"), Empower->IsActive())) return false;
	PressE();
	TestFalse(TEXT("Manual Off ends E immediately"), Empower->IsActive());
	Near(TEXT("Off starts the full three second cooldown"), Empower->GetCooldownTimeRemaining(), 3.0f);
	PressE();
	TestFalse(TEXT("Immediate On is blocked"), Empower->IsActive());
	Near(TEXT("Blocked On does not charge blood"), Blood(), 90.0f);
	AdvanceTime(2.8f);
	PressE();
	TestFalse(TEXT("On remains blocked before three seconds"), Empower->IsActive());
	AdvanceTime(0.3f);
	PressE();
	if (!TestTrue(TEXT("On succeeds after the cooldown expires naturally"), Empower->IsActive())) return false;
	TestFalse(TEXT("New On has no running cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
	PressE();
	ClearSkillCooldown();
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 10.0f);
	PressE();
	TestFalse(TEXT("On cannot spend the last blood point"), Empower->IsActive());
	Near(TEXT("Rejected On does not charge blood"), Blood(), 10.0f);
	TestFalse(TEXT("Rejected On does not create an Off cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 100.0f);
	PressE();
	if (!TestTrue(TEXT("A new On succeeds after replenishment"), Empower->IsActive())) return false;
	Near(TEXT("Repeated On charges its own initial cost once"), Blood(), 90.0f);
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 3.0f);
	AdvanceTime(1.1f);
	TestFalse(TEXT("Insufficient upkeep automatically switches Off"), Empower->IsActive());
	TestFalse(TEXT("Insufficient upkeep removes the state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered));
	TestTrue(TEXT("Automatic Off starts the cooldown"), ASC->HasMatchingGameplayTag(TBGameplayTags::Cooldown_Skill2));
	Near(TEXT("Failed upkeep does not kill or partially charge the player"), Blood(), 3.0f);
	AdvanceTime(1.1f);
	Near(TEXT("Automatic Off also stops subsequent upkeep"), Blood(), 3.0f);
	TestFalse(TEXT("Upkeep exhaustion does not grant death"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead));

	ClearSkillCooldown();
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), 100.0f);
	PressE();
	if (!TestTrue(TEXT("Empower can be enabled for interruption test"), Empower->IsActive())) return false;
	ASC->AddLooseGameplayTag(TBGameplayTags::State_Stunned);
	TestFalse(TEXT("Stun interrupts active Empower"), Empower->IsActive());
	TestFalse(TEXT("Interruption removes the Empower state"), ASC->HasMatchingGameplayTag(TBGameplayTags::State_Empowered));
	Near(TEXT("Stun starts the full Off cooldown"), Empower->GetCooldownTimeRemaining(), 3.0f);
	ASC->RemoveLooseGameplayTag(TBGameplayTags::State_Stunned);
	const float BloodAfterInterrupt = Blood();
	AdvanceTime(1.1f);
	Near(TEXT("Interruption stops upkeep"), Blood(), BloodAfterInterrupt);
	Near(TEXT("Interruption restores the original speed bonus"), Speed(), 0.12f);

	// 실제 블랙우드 Cue와 전용 Niagara를 사용해 짧은 종료 페이드 검증
	UClass* CueClass = LoadClass<ATBGameplayCue_AttachedLoop>(nullptr, TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/GCN_BW_Empowered.GCN_BW_Empowered_C"));
	if (!TestNotNull(TEXT("Real Empower visual Cue"), CueClass)) return false;
	ATBGameplayCue_AttachedLoop* Cue = World->SpawnActor<ATBGameplayCue_AttachedLoop>(CueClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
	const FObjectPropertyBase* EffectProperty = FindFProperty<FObjectPropertyBase>(CueClass, TEXT("ActiveEffect"));
	const FFloatProperty* FadeProperty = FindFProperty<FFloatProperty>(CueClass, TEXT("EffectFadeOutDuration"));
	if (!TestTrue(TEXT("Cue and fade properties are available"), Cue && EffectProperty && FadeProperty)) return false;
	Near(TEXT("Blackwood aura fades in 0.3 seconds"), FadeProperty->GetPropertyValue_InContainer(Cue), 0.3f);
	const auto CurrentEffect = [&]() { return Cast<UNiagaraComponent>(EffectProperty->GetObjectPropertyValue_InContainer(Cue)); };
	const FGameplayCueParameters CueParameters;
	Cue->HandleGameplayCue(Player, EGameplayCueEvent::WhileActive, CueParameters);
	UNiagaraComponent* Effect = CurrentEffect();
	if (!TestNotNull(TEXT("Empower aura spawns on the weapon"), Effect)) return false;
	TestEqual(TEXT("Empower uses its dedicated fade system"), Effect->GetAsset()->GetPathName(), FString(TEXT("/Game/_Assets/Particles/Blackwood/NS_BW_Empower.NS_BW_Empower")));
	Cue->HandleGameplayCue(Player, EGameplayCueEvent::Removed, CueParameters);
	TestTrue(TEXT("Off does not instantly destroy the aura"), IsValid(Effect));
	Cue->Tick(0.15f);
	const FCustomPrimitiveData& FadeData = Effect->GetCustomPrimitiveData();
	if (!TestTrue(TEXT("Fade writes per-component material data"), FadeData.Data.Num() > 0)) return false;
	Near(TEXT("Half of the fade reaches half opacity control"), FadeData.Data[0], 0.5f);
	Cue->Tick(0.16f);
	TestTrue(TEXT("Aura is fully removed after 0.3 seconds"), !IsValid(Effect) && CurrentEffect() == nullptr);
	TestFalse(TEXT("Completed fade disables the Cue tick"), Cue->IsActorTickEnabled());

	Cue->HandleGameplayCue(Player, EGameplayCueEvent::WhileActive, CueParameters);
	Effect = CurrentEffect();
	if (!TestNotNull(TEXT("Cue can restart after a fade"), Effect)) return false;
	Cue->HandleGameplayCue(Player, EGameplayCueEvent::Removed, CueParameters);
	Cue->Tick(0.1f);
	Cue->HandleGameplayCue(Player, EGameplayCueEvent::WhileActive, CueParameters);
	TestTrue(TEXT("Restart during a fade replaces the previous component"), !IsValid(Effect) && IsValid(CurrentEffect()));
	Effect = CurrentEffect();
	TestTrue(TEXT("New aura starts fully visible"), Effect->GetCustomPrimitiveData().Data.IsEmpty() || Effect->GetCustomPrimitiveData().Data[0] == 0.0f);
	Cue->Recycle();
	TestTrue(TEXT("Recycling cleans up all remaining aura components"), !IsValid(Effect) && CurrentEffect() == nullptr);
	return true;
}

#endif
