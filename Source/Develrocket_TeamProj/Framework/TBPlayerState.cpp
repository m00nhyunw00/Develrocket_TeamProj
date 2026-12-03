#include "Framework/TBPlayerState.h"

#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_BloodPulse.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "GameplayEffect.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"
#include "TBGameplayTags.h"
#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"
#include "Character/Player/TBPlayer.h"
#include "Data/TBCharacterClassData.h"
#include "Data/TBScoreInitRow.h"
#include "Components/TBBloodAbsorptionComponent.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Framework/TBGameModeBase.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBLobbyManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	constexpr float PowerDecayInterval = 0.25f;
}

ATBPlayerState::ATBPlayerState()
{
	ScoreInitTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/_Game/Data/DT_ScoreInit.DT_ScoreInit")));
	// Pawn 교체 이후에도 유지할 커스텀 ASC
	AbilitySystemComponent = CreateDefaultSubobject<UTBAbilitySystemComponent>(TEXT("AbilitySystemComponent"));

	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	// 자원 AttributeSet 생성 및 등록
	PlayerAttributeSet = CreateDefaultSubobject<UTBPlayerAttributeSet>(TEXT("BloodAttributeSet"));

	AbilitySystemComponent->AddAttributeSetSubobject(PlayerAttributeSet.Get());
}

UAbilitySystemComponent* ATBPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent.Get();
}

void ATBPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PowerDecayTimer);
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(EndPlayReason);
}

void ATBPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBPlayerState, MatchStats);
	DOREPLIFETIME_CONDITION(ATBPlayerState, PowerPoints, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATBPlayerState, PowerGaugeSettings, COND_OwnerOnly);
	DOREPLIFETIME(ATBPlayerState, SelectedClassData);
	DOREPLIFETIME_CONDITION(ATBPlayerState, bMatchMapLoaded, COND_OwnerOnly);
}

void ATBPlayerState::AddMatchKill(const FVector& Source)
{
	if (!HasAuthority())
	{
		return;
	}

	++MatchStats.Kills;
	ForceNetUpdate();
	QueueScoreReward(TEXT("PlayerKill"), Source);
}

void ATBPlayerState::AddMatchDeath()
{
	if (!HasAuthority())
	{
		return;
	}

	++MatchStats.Deaths;
	SetPowerPoints(PowerPoints * PowerGaugeSettings.PowerRetentionOnDeath);
	ForceNetUpdate();
}

void ATBPlayerState::QueueScoreReward(FName RewardType, const FVector& Source, FName FallbackType)
{
	if (!HasAuthority() || IsInactive() || IsOnlyASpectator() || !GetWorld()) return;
	const UDataTable* Table = ScoreInitTable.LoadSynchronous();
	const FTBScoreInitRow* Settings = Table ? Table->FindRow<FTBScoreInitRow>(TEXT("Default"), TEXT("ScoreInit")) : nullptr;
	if (!Settings || Settings->PointsPerFragment <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Score reward missing valid DT_ScoreInit Default row"));
		return;
	}
	const int32* Count = Settings->FragmentsByReward.Find(RewardType);
	if (!Count && !FallbackType.IsNone()) Count = Settings->FragmentsByReward.Find(FallbackType);
	if (!Count)
	{
		UE_LOG(LogTemp, Warning, TEXT("Score reward type %s is not configured in DT_ScoreInit"), *RewardType.ToString());
		return;
	}
	if (*Count <= 0) return;
	ATBPlayer* Player = GetPawn<ATBPlayer>();
	UTBBloodAbsorptionComponent* Effect = Player ? Player->FindComponentByClass<UTBBloodAbsorptionComponent>() : nullptr;
	const float Duration = Effect ? Effect->GetFlowDuration() : 1.4f;
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double ServerStart = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	if (Player) Player->ClientPlayScoreAbsorption(Source, *Count, Duration, ServerStart);
	for (int32 Index = 0; Index < *Count; ++Index)
	{
		const float Arrival = UTBBloodAbsorptionComponent::GetFragmentDelay(Index, *Count, Duration)
			+ UTBBloodAbsorptionComponent::GetFragmentTravelTime(Duration);
		FTimerHandle Timer;
		GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &ThisClass::AwardScoreFragment, Settings->PointsPerFragment), Arrival, false);
	}
}

void ATBPlayerState::AwardScoreFragment(int32 Points)
{
	if (!HasAuthority() || IsInactive() || IsOnlyASpectator() || Points <= 0) return;
	const ATBLevelManager* Level = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
	if (Level && Level->IsMatchEnded()) return;
	MatchStats.MatchScore = static_cast<int32>(FMath::Min<int64>(static_cast<int64>(MatchStats.MatchScore) + Points, MAX_int32));
	ForceNetUpdate();
}

void ATBPlayerState::RecordDamageDealt(float AppliedDamage)
{
	if (!HasAuthority() || IsInactive() || !FMath::IsFinite(AppliedDamage) || AppliedDamage <= 0.0f
		|| AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Lobby))
	{
		return;
	}

	// 첫 유효 타격에서 현재 레벨의 공통 설정을 가져와 소유 클라이언트에도 복제
	if (!bPowerGaugeSettingsInitialized)
	{
		bPowerGaugeSettingsInitialized = true;
		if (const auto* LevelManager = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass())))
		{
			PowerGaugeSettings = LevelManager->GetPowerGaugeSettings();
			ForceNetUpdate();
		}
	}

	if (PowerGaugeSettings.PowerPerDamage <= 0.0f)
	{
		return;
	}

	// 최대치에서도 유효 타격마다 감소 시작 시간 갱신
	if (PowerGaugeSettings.PowerDecayPerSecond > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PowerDecayTimer, this, &ThisClass::DecayPowerPoints,
			PowerDecayInterval, true, PowerGaugeSettings.PowerDecayDelay + PowerDecayInterval);
	}
	SetPowerPoints(PowerPoints + AppliedDamage * PowerGaugeSettings.PowerPerDamage);
}

void ATBPlayerState::DecayPowerPoints()
{
	SetPowerPoints(PowerPoints - PowerGaugeSettings.PowerDecayPerSecond * PowerDecayInterval);
	if (PowerPoints <= 0.0f)
	{
		GetWorldTimerManager().ClearTimer(PowerDecayTimer);
	}
}

void ATBPlayerState::SetPowerPoints(float NewPowerPoints)
{
	NewPowerPoints = FMath::Clamp(NewPowerPoints, 0.0f, FMath::Max(1.0f, PowerGaugeSettings.MaxPowerPoints));
	if (NewPowerPoints == PowerPoints)
	{
		return;
	}

	PowerPoints = NewPowerPoints;
	OnPowerPointsChanged.Broadcast();
	ForceNetUpdate();
}

void ATBPlayerState::OnRep_PowerGauge()
{
	OnPowerPointsChanged.Broadcast();
}

float ATBPlayerState::GetPowerDamageMultiplier() const
{
	return 1.0f + PowerGaugeSettings.MaxPowerDamageBonus * GetPowerGaugeRatio();
}

float ATBPlayerState::GetPowerGaugeRatio() const
{
	return FMath::Clamp(PowerPoints / FMath::Max(1.0f, PowerGaugeSettings.MaxPowerPoints), 0.0f, 1.0f);
}

void ATBPlayerState::InitializeGameplayData()
{
	if (!HasAuthority() || bGameplayDataInitialized || !AbilitySystemComponent)
	{
		return;
	}

	// 직업 데이터의 초기화 GE 우선, 없으면 PlayerState 값
	const UTBCharacterClassData* ClassData = GetClassData();
	const TSubclassOf<UGameplayEffect> InitEffect =
		(ClassData && ClassData->InitialBloodEffect) ? ClassData->InitialBloodEffect : InitialBloodEffect;

	if (!InitEffect)
	{
		UE_LOG(LogTemp, Warning, TEXT("InitialBloodEffect가 설정되지 않았습니다."));
		return;
	}

	FGameplayEffectContextHandle Context = AbilitySystemComponent->MakeEffectContext();
	Context.AddSourceObject(this);

	const FGameplayEffectSpecHandle Spec = AbilitySystemComponent->MakeOutgoingSpec(InitEffect, 1.0f, Context);

	if (!Spec.IsValid())
	{
		return;
	}
	
	// 초기 체력 및 탄약 설정
	const FActiveGameplayEffectHandle AppliedHandle = AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

	// 초기 설정 적용에 실패하면 종료
	if (!AppliedHandle.WasSuccessfullyApplied())
	{
		return;
	}

	// 설정된 현재 탄약을 오른쪽 표시용 기준값으로 저장
	AbilitySystemComponent->SetNumericAttributeBase(UTBPlayerAttributeSet::GetAmmoAtLastReloadAttribute(),PlayerAttributeSet->GetLoadedBlood());
	
	// 직업 데이터의 초기 어빌리티 부여 (없으면 PlayerState 값)
	AbilitySystemComponent->AddCharacterAbilities(ClassData ? ClassData->StartupAbilities : StartupAbilities);
	
	const bool bHasSkill1 = AbilitySystemComponent->GetActivatableAbilities().ContainsByPredicate(
		[](const FGameplayAbilitySpec& Spec)
		{
			return Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(TBGameplayTags::Ability_Combat_Skill1);
		});
	if (!bHasSkill1)
	{
		AbilitySystemComponent->AddCharacterAbilities({UTBGameplayAbility_BloodPulse::StaticClass()});
	}

	bGameplayDataInitialized = true;
}

bool ATBPlayerState::ResetForRespawn(FActiveGameplayEffectHandle DeathEffect)
{
	if (!HasAuthority() || !bGameplayDataInitialized || !IsValid(AbilitySystemComponent)
		|| !IsValid(PlayerAttributeSet) || PlayerAttributeSet->GetMaxBlood() <= 0.0f)
	{
		return false;
	}

	AbilitySystemComponent->CancelAllAbilities();
	if (DeathEffect.IsValid())
	{
		AbilitySystemComponent->RemoveActiveGameplayEffect(DeathEffect, -1);
	}

	if (AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Dead))
	{
		return false;
	}

	AbilitySystemComponent->SetNumericAttributeBase(UTBAttributeSetBase::GetBloodAttribute(), PlayerAttributeSet->GetMaxBlood());
	AbilitySystemComponent->SetNumericAttributeBase(UTBPlayerAttributeSet::GetLoadedBloodAttribute(), PlayerAttributeSet->GetMaxLoadedBlood());
	AbilitySystemComponent->SetNumericAttributeBase(UTBPlayerAttributeSet::GetAmmoAtLastReloadAttribute(), PlayerAttributeSet->GetLoadedBlood());
	ForceNetUpdate();
	return true;
}

void ATBPlayerState::ResetGameplayDataForClassChange()
{
	if (!HasAuthority() || !IsValid(AbilitySystemComponent))
	{
		return;
	}

	AbilitySystemComponent->CancelAllAbilities();

	// AddCharacterAbilities로 부여한 것만 제거
	AbilitySystemComponent->RemoveCharacterAbilities();
	
	bGameplayDataInitialized = false;
}

bool ATBPlayerState::ApplyClassChange(const UTBCharacterClassData* NewClassData)
{
	if (!HasAuthority() || !NewClassData)
	{
		return false;
	}

	// 같은 직업이어도 항상 GAS 정리 후 재스폰 → 다음 Possess에서 초기 데이터 다시 적용
	// 순서 중요: GAS 정리 → 새 데이터
	ResetGameplayDataForClassChange();
	SetSelectedClassData(NewClassData);

	return true;
}

void ATBPlayerState::InitializeDeathEvents()
{
	if (!HasAuthority() || bDeathEventsBound || !IsValid(AbilitySystemComponent.Get()))
	{
		return;
	}

	bDeathEventsBound = true;

	// 사망 판정은 서버 ASC에서 처리하고 사망 상태는 Pawn이 복제합니다.
	AbilitySystemComponent->RegisterGameplayTagEvent(TBGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleDeadTagChanged);

	// 혈액 감소에 따른 사망 판정은 서버에서만 수행
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UTBAttributeSetBase::GetBloodAttribute()).AddUObject(this, &ThisClass::HandleBloodChanged);
}

bool ATBPlayerState::ApplyBloodRecovery(float Amount)
{
	// 회복 승인 및 적용은 서버에서 수행
	if (!HasAuthority() || !AbilitySystemComponent || !BloodRecoveryEffect || Amount <= 0.f)
	{
		return false;
	}

	FGameplayEffectContextHandle Context = AbilitySystemComponent->MakeEffectContext();
	Context.AddSourceObject(this);

	const FGameplayEffectSpecHandle Spec = AbilitySystemComponent->MakeOutgoingSpec(BloodRecoveryEffect, 1.0f, Context);
	if (!Spec.IsValid())
	{
		return false;
	}

	// 빈칸(Data.Heal)은 적용 전에 채워야 반영됨
	Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Heal, Amount);
	return AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).WasSuccessfullyApplied();
}

bool ATBPlayerState::GetAttackDamage(const FGameplayTag& AttackId, float& OutDamage) const
{
	OutDamage = 0.0f;

	// 1단계 이전 중: DA가 지정되지 않은 BP는 기존 필드 값 유지
	const UTBCharacterClassData* Data = GetClassData();

	if (AttackId == TBGameplayTags::Ability_Combat_PrimaryAttack)
	{
		OutDamage = Data ? Data->PrimaryAttackDamage : PrimaryAttackDamage;
	}
	else if (AttackId == TBGameplayTags::Ability_Combat_SecondaryAction)
	{
		OutDamage = Data ? Data->SecondaryAttackDamage : SecondaryAttackDamage;
	}
	else if (AttackId == TBGameplayTags::Ability_Combat_Mobility)
	{
		OutDamage = Data ? Data->MobilityAttackDamage : MobilityAttackDamage;
	}
	else if (AttackId == TBGameplayTags::Ability_Combat_Melee)
	{
		OutDamage = Data ? Data->MeleeAttackDamage : MeleeAttackDamage;
	}
	else if (AttackId == TBGameplayTags::Ability_Combat_Skill1)
	{
		OutDamage = Data ? Data->Skill1Damage : Skill1Damage;
	}
	else if (AttackId == TBGameplayTags::Ability_Combat_Skill2)
	{
		OutDamage = Data ? Data->Skill2Damage : Skill2Damage;
	}
	else
	{
		return false;
	}

	return FMath::IsFinite(OutDamage) && OutDamage > 0.0f;
}

void ATBPlayerState::HandleBloodChanged(const FOnAttributeChangeData& Data)
{
	if (!HasAuthority() || !bGameplayDataInitialized || Data.NewValue > 0.0f)
	{
		return;
	}

	ATBPlayer* Player = Cast<ATBPlayer>(AbilitySystemComponent->GetAvatarActor());

	if (IsValid(Player)
		&& Player->GetAbilitySystemComponent() == AbilitySystemComponent.Get())
	{
		const ATBPlayer* Attacker = Data.GEModData
			? Cast<ATBPlayer>(Data.GEModData->EffectSpec.GetContext().GetSourceObject())
			: nullptr;
		Player->Die(IsValid(Attacker) ? Attacker->GetPlayerState<ATBPlayerState>() : nullptr);
	}
}

void ATBPlayerState::HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	ATBPlayer* Player = Cast<ATBPlayer>(AbilitySystemComponent->GetAvatarActor());

	if (IsValid(Player) && Player->GetAbilitySystemComponent() == AbilitySystemComponent.Get())
	{
		Player->HandleDeadTagChanged(Tag, NewCount);
	}
}

const UTBCharacterClassData* ATBPlayerState::GetClassData() const
{
	return SelectedClassData ? SelectedClassData.Get() : DefaultClassData.Get();
}

const UTBCharacterClassData* ATBPlayerState::GetSelectedClassData() const
{
	return SelectedClassData.Get();
}

void ATBPlayerState::SetSelectedClassData(const UTBCharacterClassData* NewClassData)
{
	if (!HasAuthority() || !NewClassData || SelectedClassData == NewClassData)
	{
		return;
	}

	SelectedClassData = NewClassData;
	ForceNetUpdate();

	// 서버(호스트)는 OnRep이 호출되지 않으므로 직접 알림
	OnClassDataChangedEvent.Broadcast();
}

void ATBPlayerState::ClearSelectedClassData()
{
	if (!HasAuthority() || !SelectedClassData)
	{
		return;
	}

	ResetGameplayDataForClassChange();
	SelectedClassData = nullptr;
	ForceNetUpdate();

	// 서버(호스트)는 OnRep이 호출되지 않으므로 직접 알림
	OnClassDataChangedEvent.Broadcast();
}

void ATBPlayerState::OnRep_SelectedClassData()
{
	OnClassDataChangedEvent.Broadcast();
}

// 로비 직업 변경 신청 ----------------------

void ATBPlayerState::RequestClassChange(const UTBCharacterClassData* ClassData)
{
	if (!ClassData)
	{
		return;
	}

	// 호스트(리슨서버)는 서버라서 바로 실행됨
	ServerRequestClassChange(ClassData);
}

void ATBPlayerState::ServerReportMatchMapLoaded_Implementation()
{
	// 중복 보고(재시도 등)는 한 번만 처리
	if (bMatchMapLoaded)
	{
		return;
	}
	bMatchMapLoaded = true;
	ForceNetUpdate();   // 클라가 확인 후 재보고를 멈추도록 빨리 복제

	// 판정은 LevelManager가 담당 (전원 보고 + 인원 충족이면 매치 시작)
	if (ATBLevelManager* LevelManager = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass())))
	{
		LevelManager->HandlePlayerMatchMapLoaded(this);
	}
}

void ATBPlayerState::ServerRequestClassChange_Implementation(const UTBCharacterClassData* ClassData)
{
	APlayerController* PC = GetPlayerController();
	ATBLobbyManager* Manager = Cast<ATBLobbyManager>(
		UGameplayStatics::GetActorOfClass(this, ATBLobbyManager::StaticClass()));
	ATBGameModeBase* GameMode = GetWorld()->GetAuthGameMode<ATBGameModeBase>();

	// 로비가 아닌 맵이면 LobbyManager가 없어서 거절
	if (!PC || !Manager || !GameMode)
	{
		ClientClassChangeResult(ETBClassChangeResult::NotInLobby);
		return;
	}

	// 1. 결재: 규칙 확인 + 장부 기록(직업, 준비 해제)
	const ETBClassChangeResult Result = Manager->ApproveClassChange(this, ClassData);
	ClientClassChangeResult(Result);

	if (Result != ETBClassChangeResult::Approved)
	{
		return;
	}

	// 2. 승인 후: 내 데이터 교체 → GameMode가 폰 재스폰
	if (ApplyClassChange(ClassData))
	{
		GameMode->RespawnPlayerInPlace(PC);
	}
}

void ATBPlayerState::ClientClassChangeResult_Implementation(ETBClassChangeResult Result)
{
	OnClassChangeResult.Broadcast(Result);
}

// 직업 데이터 기반 조회 ----------------------
// 1단계 이전 중: DA가 지정되지 않은 BP는 기존 필드 값 유지

float ATBPlayerState::GetPrimaryAttackDamage() const
{
	const UTBCharacterClassData* Data = GetClassData();
	return Data ? Data->PrimaryAttackDamage : PrimaryAttackDamage;
}

float ATBPlayerState::GetMeleeAttackDamage() const
{
	const UTBCharacterClassData* Data = GetClassData();
	return Data ? Data->MeleeAttackDamage : MeleeAttackDamage;
}

float ATBPlayerState::GetPrimaryAttackRange() const
{
	const UTBCharacterClassData* Data = GetClassData();
	return Data ? Data->PrimaryAttackRange : PrimaryAttackRange;
}

float ATBPlayerState::GetPrimaryAttackInterval() const
{
	const UTBCharacterClassData* Data = GetClassData();
	if (!Data)
	{
		return PrimaryAttackInterval;
	}

	// 카메라 반동과 동일한 조준 판정으로 이번 발사의 쿨다운 결정
	const ATBPlayer* Player = AbilitySystemComponent ? Cast<ATBPlayer>(AbilitySystemComponent->GetAvatarActor()) : nullptr;
	if (Player && Player->IsAiming())
	{
		return Data->PrimaryAttackInterval * Data->AimPrimaryAttackIntervalMultiplier;
	}

	return Data->PrimaryAttackInterval;
}

TSubclassOf<UGameplayEffect> ATBPlayerState::GetPrimaryAttackCooldownEffectClass() const
{
	const UTBCharacterClassData* Data = GetClassData();
	return (Data && Data->PrimaryAttackCooldownEffectClass) ? Data->PrimaryAttackCooldownEffectClass : PrimaryAttackCooldownEffectClass;
}
