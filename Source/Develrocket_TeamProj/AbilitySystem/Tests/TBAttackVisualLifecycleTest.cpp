#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/TBGameplayAbility_Action.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/GameplayCues/TBGameplayCue_AmanaiAttackVisual.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/Player/TBAmanai.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/TBPlayerState.h"
#include "GameplayCueManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "TBGameplayTags.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBAttackVisualLifecycleTest, "Develrocket.Combat.AttackVisual.AbilityEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTBAttackVisualLifecycleTest::RunTest(const FString& Parameters)
{
	UClass* PlayerClass = LoadClass<ATBAmanai>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_Amanai.BP_Amanai_C"));
	UClass* StateClass = LoadClass<ATBPlayerState>(nullptr, TEXT("/Game/_Game/Blueprints/Characters/Player/Amanai/BP_TBPlayerState_Amanai.BP_TBPlayerState_Amanai_C"));
	UClass* CueClass = LoadClass<UTBGameplayCue_AmanaiAttackVisual>(nullptr, TEXT("/Game/_Game/Blueprints/AbilitySystem/GameplayCues/GCN_AM_AttackVisual.GCN_AM_AttackVisual_C"));
	UTBCharacterClassData* ClassData = LoadObject<UTBCharacterClassData>(nullptr, TEXT("/Game/_Game/Data/Characters/DA_Amanai.DA_Amanai"));
	if (!TestNotNull(TEXT("Amanai character BP"), PlayerClass)
		|| !TestNotNull(TEXT("Amanai PlayerState BP"), StateClass)
		|| !TestNotNull(TEXT("Amanai attack Cue BP"), CueClass)
		|| !TestNotNull(TEXT("Amanai class data"), ClassData))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Isolated game world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	TArray<TWeakObjectPtr<UTBAbilitySystemComponent>> TestAbilitySystems;
	ON_SCOPE_EXIT
	{
		for (const TWeakObjectPtr<UTBAbilitySystemComponent>& WeakASC : TestAbilitySystems)
		{
			if (UTBAbilitySystemComponent* ASC = WeakASC.Get()) ASC->CancelAllAbilities();
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	UGameplayCueManager* CueManager = UAbilitySystemGlobals::Get().GetGameplayCueManager();
	if (!TestNotNull(TEXT("GameplayCue manager"), CueManager)) return false;
	CueManager->InitializeRuntimeObjectLibrary();

	// 테스트 인스턴스에만 ASC를 연결하며 에셋 CDO와 기존 레벨은 변경하지 않음
	FObjectPropertyBase* ASCProperty = FindFProperty<FObjectPropertyBase>(ATBAmanai::StaticClass(), TEXT("AbilitySystemComponent"));
	if (!TestNotNull(TEXT("Character ASC property"), ASCProperty)) return false;
	const auto SpawnPlayer = [&](float X, UTBAbilitySystemComponent*& OutASC) -> ATBAmanai*
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.ObjectFlags |= RF_Transient;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATBAmanai* Player = World->SpawnActor<ATBAmanai>(PlayerClass, FVector(X, 0.0, 100.0), FRotator::ZeroRotator, SpawnParameters);
		ATBPlayerState* State = World->SpawnActor<ATBPlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
		if (!Player || !State) return nullptr;
		OutASC = Cast<UTBAbilitySystemComponent>(State->GetAbilitySystemComponent());
		if (!OutASC) return nullptr;
		TestAbilitySystems.Add(OutASC);
		Player->SetPlayerState(State);
		ASCProperty->SetObjectPropertyValue_InContainer(Player, OutASC);
		Player->GetMesh()->InitAnim(true);
		OutASC->InitAbilityActorInfo(State, Player);
		State->SetSelectedClassData(ClassData);
		State->InitializeGameplayData();
		return State->IsGameplayDataInitialized() ? Player : nullptr;
	};
	UTBAbilitySystemComponent* ASC = nullptr;
	UTBAbilitySystemComponent* OtherASC = nullptr;
	ATBAmanai* Player = SpawnPlayer(0.0f, ASC);
	ATBAmanai* OtherPlayer = SpawnPlayer(400.0f, OtherASC);
	if (!TestNotNull(TEXT("Initialized Amanai"), Player)
		|| !TestNotNull(TEXT("Initialized second Amanai"), OtherPlayer)) return false;

	const auto FindHandle = [](UTBAbilitySystemComponent* AbilitySystem, const FGameplayTag& Tag)
	{
		for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Tag)) return Spec.Handle;
		}
		return FGameplayAbilitySpecHandle();
	};
	const auto TrailCount = [](AActor* Actor, FName CueTag)
	{
		int32 Count = 0;
		TInlineComponentArray<UNiagaraComponent*> Components(Actor);
		for (const UNiagaraComponent* Component : Components)
		{
			if (IsValid(Component) && Component->IsRegistered() && Component->ComponentHasTag(CueTag)) ++Count;
		}
		return Count;
	};
	const FGameplayAbilitySpecHandle GuardHandle = FindHandle(ASC, TBGameplayTags::Ability_Combat_SecondaryAction);
	const FGameplayAbilitySpecHandle PrimaryHandle = FindHandle(ASC, TBGameplayTags::Ability_Combat_PrimaryAttack);
	const FGameplayAbilitySpecHandle OtherGuardHandle = FindHandle(OtherASC, TBGameplayTags::Ability_Combat_SecondaryAction);
	if (!TestTrue(TEXT("Guard and primary abilities are granted"), GuardHandle.IsValid() && PrimaryHandle.IsValid() && OtherGuardHandle.IsValid())) return false;

	const FGameplayTag GuardTag = TBGameplayTags::GameplayCue_Amanai_Attack_Guard;
	const FGameplayTag HeavyTag = TBGameplayTags::GameplayCue_Amanai_Attack_HeavyAttack;
	const UTBGameplayCue_AmanaiAttackVisual* Cue = CueClass->GetDefaultObject<UTBGameplayCue_AmanaiAttackVisual>();
	FGameplayCueParameters HeavyParameters;
	HeavyParameters.OriginalTag = HeavyTag;
	HeavyParameters.EffectCauser = Player;
	TestTrue(TEXT("Independent heavy trail starts on the same actor"), Cue->OnActive_Implementation(Player, HeavyParameters));
	TestEqual(TEXT("Independent heavy trail has both hands"), TrailCount(Player, HeavyTag.GetTagName()), 2);

	TestTrue(TEXT("Other actor starts Guard"), OtherASC->TryActivateAbility(OtherGuardHandle));
	if (!TestTrue(TEXT("Guard activates through the actual ASC"), ASC->TryActivateAbility(GuardHandle))) return false;
	UTBGameplayAbility_Action* Guard = Cast<UTBGameplayAbility_Action>(ASC->FindAbilitySpecFromHandle(GuardHandle)->GetPrimaryInstance());
	if (!TestNotNull(TEXT("Guard runtime instance"), Guard)
		|| !TestTrue(TEXT("Guard remains active after commit"), Guard->IsActive())) return false;
	TestTrue(TEXT("Guard owns an active GameplayCue"), ASC->HasMatchingGameplayTag(GuardTag));
	TestEqual(TEXT("Guard creates two tagged blade trails"), TrailCount(Player, GuardTag.GetTagName()), 2);
	TestEqual(TEXT("Other actor has independent Guard trails"), TrailCount(OtherPlayer, GuardTag.GetTagName()), 2);

	// 실제 서버 전환과 동일한 CancelAbility -> 다음 공격 활성화 순서
	ASC->CancelAbilityHandle(GuardHandle);
	TestFalse(TEXT("Cancelled Guard is inactive"), Guard->IsActive());
	TestFalse(TEXT("Cancellation removes the owned Cue tag"), ASC->HasMatchingGameplayTag(GuardTag));
	TestEqual(TEXT("Cancellation removes both Guard trails immediately"), TrailCount(Player, GuardTag.GetTagName()), 0);
	TestEqual(TEXT("Cancellation preserves another attack tag"), TrailCount(Player, HeavyTag.GetTagName()), 2);
	TestEqual(TEXT("Cancellation preserves the other character"), TrailCount(OtherPlayer, GuardTag.GetTagName()), 2);
	TestTrue(TEXT("Primary attack can activate immediately after Guard cancellation"), ASC->TryActivateAbility(PrimaryHandle));
	TestEqual(TEXT("Primary attack does not inherit the Guard trail"), TrailCount(Player, GuardTag.GetTagName()), 0);
	ASC->CancelAbilityHandle(PrimaryHandle);
	Cue->OnRemove_Implementation(Player, HeavyParameters);
	OtherASC->CancelAbilityHandle(OtherGuardHandle);

	// 테스트 ASC의 쿨다운과 자원만 초기화하여 같은 어빌리티를 다시 실행
	ASC->RemoveActiveEffects(FGameplayEffectQuery());
	ASC->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), ASC->GetNumericAttribute(UTBAttributeSetBase::GetMaxBloodAttribute()));
	if (!TestTrue(TEXT("Same Guard ability reactivates"), ASC->TryActivateAbility(GuardHandle))) return false;
	TestEqual(TEXT("Reactivation creates exactly two fresh trails"), TrailCount(Player, GuardTag.GetTagName()), 2);

	// 방출 타이머가 먼저 끝나 이미 fade 중인 컴포넌트도 어빌리티 종료 시 정리
	TInlineComponentArray<UNiagaraComponent*> GuardComponents(Player);
	for (UNiagaraComponent* Component : GuardComponents)
	{
		if (IsValid(Component) && Component->ComponentHasTag(GuardTag.GetTagName()))
		{
			Component->ComponentTags.Remove(FName(TEXT("TB.AttackVisual.Emitting")));
			Component->Deactivate();
		}
	}
	Guard->EndAbility(GuardHandle, Guard->GetCurrentActorInfo(), Guard->GetCurrentActivationInfo(), false, false);
	TestFalse(TEXT("Normal completion removes the owned Cue tag"), ASC->HasMatchingGameplayTag(GuardTag));
	TestEqual(TEXT("Normal completion also removes already-fading blade trails"), TrailCount(Player, GuardTag.GetTagName()), 0);
	return true;
}

#endif
