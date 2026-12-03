#include "Framework/TBLevelManager.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystemComponent.h"
#include "Components/DaySystemComponent.h"
#include "Components/TBSpawnManagerComponent.h"
#include "Framework/TBSpawnPoolDataAsset.h"
#include "Framework/TBPlayerState.h"
#include "Framework/TBGameModeBase.h"

#include "Kismet/GameplayStatics.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/Monster/TBMonster.h"
#include "Character/Player/TBPlayer.h"
#include "Net/UnrealNetwork.h"
#include "PCG/CityLayoutCoordinator.h"
#include "TimerManager.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/GameInstance.h"
#include "Framework/TBMatchResultSubsystem.h"
#include "TBGameplayTags.h"

namespace
{
	constexpr float OutOfBoundsDamageInterval = 0.25f;
}

ATBLevelManager::ATBLevelManager()
{
	SpawnManager = CreateDefaultSubobject<UTBSpawnManagerComponent>(TEXT("SpawnManager"));
	DaySystem = CreateDefaultSubobject<UDaySystemComponent>(TEXT("DaySystem"));
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;
}

void ATBLevelManager::BeginPlay()
{
	Super::BeginPlay();
	
	if (HasAuthority())
	{
		InitializeAutoStart();
	}
	
	// 맵에 있는 Coordinator 하나 찾기
	ACityLayoutCoordinator* City = Cast<ACityLayoutCoordinator>(
		UGameplayStatics::GetActorOfClass(this, ACityLayoutCoordinator::StaticClass()));
	
	if (!City)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBLevel] CityLayoutCoordinator not found"));
		return;
	}
	
	// 이미 생성이 끝났으면 바로 처리
	if (City->bLocalCityReady==true)
	{
		HandleCityReady(City->Layout.Seed, City->Layout.Revision);
	}
	else
	{
		// Dynamic 델리게이트 구축
		City->OnLocalCityReady.AddDynamic(this, &ATBLevelManager::HandleCityReady);
	}
}

void ATBLevelManager::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBLevelManager, bMatchStarted);
	DOREPLIFETIME(ATBLevelManager, bSearchingForSpawn);
	DOREPLIFETIME(ATBLevelManager, bAutoStartMode);
	DOREPLIFETIME(ATBLevelManager, MatchEndServerTime);
	DOREPLIFETIME(ATBLevelManager, bMatchEnded);
	DOREPLIFETIME(ATBLevelManager, MatchWinner);
}

void ATBLevelManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(MatchSpawnRetryTimer);
	GetWorldTimerManager().ClearTimer(PendingSpawnRetryTimer);
	GetWorldTimerManager().ClearTimer(AutoStartTimeoutHandle);
	GetWorldTimerManager().ClearTimer(ReportLoadedRetryTimer);
	GetWorldTimerManager().ClearTimer(MatchTimerHandle);
	GetWorldTimerManager().ClearTimer(OutOfBoundsDamageTimer);
	GetWorldTimerManager().ClearTimer(ReturnToLobbyHandle);
	for (auto& Entry : PlayerRespawns)
	{
		GetWorldTimerManager().ClearTimer(Entry.Value.Timer);
	}
	PlayerRespawns.Reset();
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	ATBGameModeBase::SeamlessTravelPlayerEvent.Remove(SeamlessTravelHandle);
	PendingSpawnRequests.Empty();
	Super::EndPlay(EndPlayReason);
}

void ATBLevelManager::HandleCityReady(int32 Seed, int32 Revision)
{
	if (bLocalCityReady)
	{
		return;   // 중복 방지
	}

	bLocalCityReady = true;
	if (HasAuthority() && SpawnManager)
	{
		// 도시 생성 완료 후 서버에서 풀을 준비하고 스폰 검사를 시작합니다.
		InitializeSpawnPools();
		SpawnManager->StartSpawning();
	}
	UE_LOG(LogTemp, Log, TEXT("[TBLevel] Local city ready (Seed=%d, Rev=%d)"), Seed, Revision);

	OnLocalCityReadyEvent.Broadcast();   // 위젯: "START 활성화해도 됨"

	// 호스트·클라 모두 자기 로딩 완료를 서버에 보고 → 서버는 전원 보고를 받아야 자동 시작
	ReportLocalMatchMapLoaded();

	TryAutoStart();
}

void ATBLevelManager::ReportLocalMatchMapLoaded()
{
	// 데디케이티드 서버는 보고할 로컬 플레이어가 없음
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ATBPlayerState* PS = PC ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
	// Owner(=내 PC)까지 복제돼야 Server RPC가 서버로 전달됨 (없으면 조용히 버려짐)
	// Seamless Travel 직후 클라는 로비에서 넘어온 이전 PC가 남아 있고, 그 PlayerState는 이미 파괴된 상태일 수 있음
	if (!IsValid(PS) || PS->GetOwner() != PC)
	{
		PS = nullptr;
	}

	// 서버가 받았음이 복제로 확인되면 끝
	if (PS && PS->HasReportedMatchMapLoaded())
	{
		GetWorldTimerManager().ClearTimer(ReportLoadedRetryTimer);
		return;
	}

	// 클라는 PlayerController·PlayerState 복제가 도시 생성보다 늦게 올 수 있고,
	// Seamless Travel이면 보고가 곧 교체될 이전 PlayerState로 갈 수 있음
	// → 서버 확인(새 PlayerState의 bMatchMapLoaded)이 올 때까지 재시도 (서버는 중복 보고를 무시)
	if (!GetWorldTimerManager().IsTimerActive(ReportLoadedRetryTimer))
	{
		GetWorldTimerManager().SetTimer(ReportLoadedRetryTimer, this, &ThisClass::ReportLocalMatchMapLoaded, 0.5f, true);
	}

	if (!PS)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[TBLevel] 로딩 완료 보고: %s"), *PS->GetPlayerName());
	// 호스트(서버)에서 호출하면 RPC가 아니라 바로 실행됨 → 값이 바로 true라 다음 확인에서 타이머 정리
	PS->ServerReportMatchMapLoaded();
	if (PS->HasReportedMatchMapLoaded())
	{
		GetWorldTimerManager().ClearTimer(ReportLoadedRetryTimer);
	}
}

void ATBLevelManager::HandlePlayerMatchMapLoaded(APlayerState* PlayerState)
{
	if (!HasAuthority())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[TBLevel] %s 로딩 완료 (%d명 완료)"), *GetNameSafe(PlayerState), CountLoadedPlayers());
	TryAutoStart();
}

int32 ATBLevelManager::CountLoadedPlayers() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState)
	{
		return 0;
	}

	// PlayerArray 기준이라 보고 후 나간 플레이어는 자동으로 빠짐
	int32 Count = 0;
	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		const ATBPlayerState* TBPlayerState = Cast<ATBPlayerState>(PlayerState);
		if (TBPlayerState && !TBPlayerState->IsInactive() && TBPlayerState->HasReportedMatchMapLoaded())
		{
			++Count;
		}
	}
	return Count;
}

bool ATBLevelManager::HasConfiguredSpawnPools() const
{
	// 데이터 에셋이 있으면 빈 배열이어도 이전 설정을 대신 사용하지 않습니다.
	return SpawnPoolDataAsset ? !SpawnPoolDataAsset->SpawnEntries.IsEmpty() : !SpawnPools.IsEmpty();
}

void ATBLevelManager::InitializeSpawnPools()
{
	// 이미 생성된 런타임 풀의 액터 목록을 잃지 않도록 한 번만 초기화합니다.
	if (!HasAuthority() || bSpawnPoolsInitialized) return;
	bSpawnPoolsInitialized = true;
	if (SpawnPoolDataAsset)
	{
		if (!SpawnPools.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[TBLevel] Spawn pool data asset takes precedence over legacy instance settings."));
		}
		for (const FTBSpawnPoolConfig& Config : SpawnPoolDataAsset->SpawnEntries)
		{
			RuntimeSpawnPools.AddDefaulted_GetRef().Config = Config;
		}
		return;
	}
	// 데이터 에셋이 없을 때만 이전 레벨 인스턴스의 설정을 복사합니다.
	for (const FTBSpawnPoolEntry& Legacy : SpawnPools)
	{
		FTBSpawnPoolConfig& Config = RuntimeSpawnPools.AddDefaulted_GetRef().Config;
		Config.ActorClass = Legacy.ActorClass;
		Config.MaxActiveCount = Legacy.MaxActiveCount;
		Config.PoolSize = Legacy.PoolSize;
		Config.SpawnInterval = Legacy.SpawnInterval;
	}
}
bool ATBLevelManager::StartMatch()
{
	// 서버만, 한 번만, 도시가 준비된 뒤에만
	if (!HasAuthority() || bMatchStarted || !bLocalCityReady)
	{
		return false;
	}
	if (bSearchingForSpawn) return true;
	bSearchingForSpawn = true;
	MatchRetryCount = 0;
	OnRep_SearchingForSpawn();
	ForceNetUpdate();
	RetryMatchSpawn();
	if (bSearchingForSpawn)
	{
		GetWorldTimerManager().SetTimer(MatchSpawnRetryTimer, this, &ThisClass::RetryMatchSpawn, FMath::Max(0.1f, SpawnRetryInterval), true);
	}
	return true;
}

void ATBLevelManager::RecordPlayerDeath(ATBPlayerState& Victim, ATBPlayerState* Killer, const FVector& DeathLocation)
{
	// 시간 종료 후에는 점수 동결
	if (!HasAuthority() || !bMatchStarted || bMatchEnded)
	{
		return;
	}

	Victim.AddMatchDeath();

	if (IsValid(Killer) && Killer != &Victim && !Killer->IsInactive())
	{
		Killer->AddMatchKill(PointsPerPlayerKill, DeathLocation);
	}
}

void ATBLevelManager::QueuePlayerRespawn(ATBPlayer& DeadPawn, FActiveGameplayEffectHandle DeathEffect)
{
	if (!HasAuthority() || !bMatchStarted || bMatchEnded || !DeadPawn.IsDead())
	{
		return;
	}

	APlayerController* Controller = Cast<APlayerController>(DeadPawn.GetController());
	ATBPlayerState* PlayerState = DeadPawn.GetPlayerState<ATBPlayerState>();
	if (!IsValid(Controller) || !IsValid(PlayerState))
	{
		return;
	}

	const TWeakObjectPtr<APlayerController> ControllerKey(Controller);
	if (PlayerRespawns.Contains(ControllerKey))
	{
		return;
	}

	FPlayerRespawnRequest& Request = PlayerRespawns.Add(ControllerKey);
	Request.DeadPawn = &DeadPawn;
	Request.PlayerState = PlayerState;
	Request.DeathEffect = DeathEffect;
	const FTimerDelegate Attempt = FTimerDelegate::CreateUObject(this, &ThisClass::TryRespawnPlayer, ControllerKey);
	// 기본 부활 시간보다 긴 캐릭터별 사망 연출 구간 보장
	const float RespawnDelay = FMath::Max(PlayerRespawnDelay, DeadPawn.GetMinimumRespawnDelay());
	GetWorldTimerManager().SetTimer(Request.Timer, Attempt, FMath::Max(0.01f, RespawnDelay), false);
}

void ATBLevelManager::TryRespawnPlayer(TWeakObjectPtr<APlayerController> ControllerKey)
{
	FPlayerRespawnRequest* Request = PlayerRespawns.Find(ControllerKey);
	if (!Request)
	{
		return;
	}

	APlayerController* Controller = ControllerKey.Get();
	ATBPlayerState* PlayerState = Request->PlayerState.Get();
	ATBPlayer* DeadPawn = Request->DeadPawn.Get();
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (!IsValid(GameMode) || !bMatchStarted || bMatchEnded || GameMode->HasMatchEnded()
		|| !IsValid(Controller) || !IsValid(PlayerState) || PlayerState->IsInactive()
		|| PlayerState->IsOnlyASpectator() || Controller->GetPlayerState<ATBPlayerState>() != PlayerState
		|| (Controller->GetPawn() && Controller->GetPawn() != DeadPawn))
	{
		PlayerRespawns.Remove(ControllerKey);
		return;
	}

	UClass* PawnClass = GameMode->GetDefaultPawnClassForController(Controller);
	if (!PawnClass || !PawnClass->IsChildOf<ATBPlayer>())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBLevel] Cannot respawn %s with Pawn class %s."), *GetNameSafe(Controller), *GetNameSafe(PawnClass));
		PlayerRespawns.Remove(ControllerKey);
		return;
	}

	FTransform SpawnTransform;
	if (GameMode->PlayerCanRestart(Controller) && FindSafePlayerSpawn(PawnClass, DeadPawn, SpawnTransform))
	{
		if (!PlayerState->ResetForRespawn(Request->DeathEffect))
		{
			UE_LOG(LogTemp, Warning, TEXT("[TBLevel] Could not reset GAS state for %s."), *GetNameSafe(Controller));
			PlayerRespawns.Remove(ControllerKey);
			return;
		}
		Request->DeathEffect.Invalidate();

		if (Controller->GetPawn())
		{
			Controller->UnPossess();
		}

		GameMode->RestartPlayerAtTransform(Controller, SpawnTransform);
		if (IsValid(Controller->GetPawn()))
		{
			// GAS 리셋·새 폰 Possess가 끝난 뒤라 ASC Avatar가 새 폰으로 바뀐 상태
			if (ATBCharacterBase* NewCharacter = Cast<ATBCharacterBase>(Controller->GetPawn()))
			{
				HandlePlayerSpawned(*NewCharacter, RespawnInvulnerabilityDuration);
			}
			PlayerRespawns.Remove(ControllerKey);
			if (IsValid(DeadPawn))
			{
				DeadPawn->Destroy();
			}
			return;
		}
	}

	const FTimerDelegate Attempt = FTimerDelegate::CreateUObject(this, &ThisClass::TryRespawnPlayer, ControllerKey);
	if (FPlayerRespawnRequest* Pending = PlayerRespawns.Find(ControllerKey))
	{
		GetWorldTimerManager().SetTimer(Pending->Timer, Attempt, FMath::Max(0.1f, SpawnRetryInterval), false);
	}
}

void ATBLevelManager::HandlePlayerSpawned(ATBCharacterBase& Character, float InvulnerabilityDuration)
{
	if (!HasAuthority())
	{
		return;
	}

	Character.ApplyInvulnerability(InvulnerabilityDuration);

	// 서버에서 실행하면 ASC가 모든 클라이언트에 전달 → 각자 캐릭터 위치에 1회 재생
	if (UAbilitySystemComponent* ASC = Character.GetAbilitySystemComponent())
	{
		ASC->ExecuteGameplayCue(TBGameplayTags::GameplayCue_Player_Spawn, ASC->MakeEffectContext());
	}
}

void ATBLevelManager::RecordMonsterKill(ATBPlayerState& Killer, int32 KillRewardScore, const FVector& DeathLocation)
{
	if (!HasAuthority() || !bMatchStarted || bMatchEnded || Killer.IsInactive())
	{
		return;
	}

	Killer.AddMatchScore(KillRewardScore >= 0 ? KillRewardScore : PointsPerMonsterKill, DeathLocation);
}

bool ATBLevelManager::RecordCitizenElimination(ATBPlayerState& Killer, int32 Score, const FVector& DeathLocation)
{
	if (!HasAuthority() || !bMatchStarted || bMatchEnded || Killer.IsInactive() || Killer.IsOnlyASpectator()) return false;
	Killer.AddMatchScore(Score, DeathLocation);
	return true;
}

void ATBLevelManager::RetryMatchSpawn()
{
	if (!HasAuthority() || !bSearchingForSpawn || bMatchStarted) return;
	if (!PlacePlayersAroundCity())
	{
		if (++MatchRetryCount % 10 == 0) UE_LOG(LogTemp, Warning, TEXT("[TBLevel] 안전한 시작 위치 탐색을 계속 재시도 중입니다. Floor 설정과 주변 공간을 확인하세요. (%d회)"), MatchRetryCount);
		return;
	}
	GetWorldTimerManager().ClearTimer(MatchSpawnRetryTimer);
	bSearchingForSpawn = false;
	bMatchStarted = true;

	// 시작 위치 배치가 확정된 뒤 모든 플레이어에게 시간 무적 부여
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (ATBCharacterBase* Character = PC ? Cast<ATBCharacterBase>(PC->GetPawn()) : nullptr)
		{
			HandlePlayerSpawned(*Character, MatchStartInvulnerabilityDuration);
		}
	}

	StartMatchTimer();
	OnRep_SearchingForSpawn();
	OnRep_MatchStarted();
	ForceNetUpdate();
}

void ATBLevelManager::OnRep_SearchingForSpawn()
{
	OnSpawnSearchChangedEvent.Broadcast();
}

bool ATBLevelManager::PlacePlayersAroundCity()
{
	UWorld* World = GetWorld();
	if (!World) return false;

	TArray<ACharacter*> Characters;
	TArray<AActor*> IgnoredPlayers;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC)) continue;
		ACharacter* Character = Cast<ACharacter>(PC->GetPawn());
		if (!IsValid(Character) || !Character->GetCapsuleComponent())
		{
			UE_LOG(LogTemp, Warning, TEXT("[TBLevel] 플레이어 Pawn이 준비되지 않았습니다."));
			return false;
		}
		Characters.Add(Character);
		IgnoredPlayers.Add(Character);
	}
	if (Characters.IsEmpty()) return false;

	TArray<FVector> Locations;
	TArray<FTransform> SpawnTransforms;
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		FTransform SpawnTransform;
		if (!FindSafePlayerSpawnInternal(Characters[Index], Characters[Index], IgnoredPlayers, Locations, SpawnTransform)) return false;
		SpawnTransforms.Add(SpawnTransform);
		Locations.Add(SpawnTransform.GetLocation());
	}

	TArray<FTransform> OriginalTransforms;
	TArray<FRotator> OriginalControlRotations;
	for (ACharacter* Character : Characters) OriginalTransforms.Add(Character->GetActorTransform());
	for (ACharacter* Character : Characters) OriginalControlRotations.Add(Character->GetControlRotation());
	for (int32 Index = 0; Index < Characters.Num(); ++Index)
	{
		const FRotator Facing = SpawnTransforms[Index].Rotator();
		if (!Characters[Index]->TeleportTo(Locations[Index], Facing, false, false))
		{
			for (int32 Previous = 0; Previous < Index; ++Previous)
			{
				Characters[Previous]->SetActorTransform(OriginalTransforms[Previous], false, nullptr, ETeleportType::TeleportPhysics);
				if (AController* Controller = Characters[Previous]->GetController()) Controller->SetControlRotation(OriginalControlRotations[Previous]);
			}
			return false;
		}
		if (AController* Controller = Characters[Index]->GetController()) Controller->SetControlRotation(Facing);
	}
	return true;
}

bool ATBLevelManager::FindSafePlayerSpawn(TSubclassOf<ACharacter> CharacterClass, AActor* IgnoredActor, FTransform& OutSpawnTransform) const
{
	if (!HasAuthority() || !bLocalCityReady || !CharacterClass) return false;
	const ACharacter* Character = CharacterClass->GetDefaultObject<ACharacter>();
	return FindSafePlayerSpawnInternal(Character, IgnoredActor, {}, {}, OutSpawnTransform);
}

bool ATBLevelManager::RequestSafePlayerSpawn(TSubclassOf<ACharacter> CharacterClass, AActor* IgnoredActor, FTBSpawnLocationReady OnReady)
{
	if (!HasAuthority() || !CharacterClass || !OnReady.IsBound()) return false;
	FTBPendingSpawnRequest& Request = PendingSpawnRequests.AddDefaulted_GetRef();
	Request.CharacterClass = CharacterClass;
	Request.IgnoredActor = IgnoredActor;
	Request.OnReady = OnReady;
	if (!GetWorldTimerManager().IsTimerActive(PendingSpawnRetryTimer))
	{
		GetWorldTimerManager().SetTimer(PendingSpawnRetryTimer, this, &ThisClass::RetryPendingSpawns, FMath::Max(0.1f, SpawnRetryInterval), true, 0.01f);
	}
	return true;
}

void ATBLevelManager::RetryPendingSpawns()
{
	if (!HasAuthority()) return;
	TArray<FTBPendingSpawnRequest> Requests = MoveTemp(PendingSpawnRequests);
	PendingSpawnRequests.Reset();
	TArray<FVector> ReservedLocations;
	for (const FTBPendingSpawnRequest& Request : Requests)
	{
		if (!Request.OnReady.IsBound() || !Request.CharacterClass) continue;
		FTransform SpawnTransform;
		const ACharacter* Character = Request.CharacterClass->GetDefaultObject<ACharacter>();
		if (bLocalCityReady && FindSafePlayerSpawnInternal(Character, Request.IgnoredActor.Get(), {}, ReservedLocations, SpawnTransform))
		{
			ReservedLocations.Add(SpawnTransform.GetLocation());
			Request.OnReady.ExecuteIfBound(SpawnTransform);
		}
		else PendingSpawnRequests.Add(Request);
	}
	if (PendingSpawnRequests.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(PendingSpawnRetryTimer);
		PendingRetryCount = 0;
	}
	else if (++PendingRetryCount % 10 == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBLevel] 리스폰 위치를 계속 탐색 중입니다. Floor 설정과 주변 공간을 확인하세요. (대기 %d명)"), PendingSpawnRequests.Num());
	}
}

bool ATBLevelManager::GetSpawnFloorSearchParameters(AActor*& OutFloor, FBox& OutBounds, int32& OutMaxAttempts, float& OutTraceHeight) const
{
	OutFloor = SpawnFloor.Get();
	if (!IsValid(OutFloor))
	{
		TArray<AActor*> Floors;
		if (!SpawnFloorTag.IsNone()) UGameplayStatics::GetAllActorsWithTag(this, SpawnFloorTag, Floors);
		if (Floors.Num() != 1) return false;
		OutFloor = Floors[0];
	}
	if (!IsValid(OutFloor)) return false;
	OutBounds = OutFloor->GetComponentsBoundingBox(false, false);
	if (IsValid(SpawnArea))
	{
		const FBox AreaBounds = SpawnArea->GetComponentsBoundingBox(true, false);
		if (!AreaBounds.IsValid) return false;

		// 바닥의 높이 범위는 유지하고 XY 탐색 영역만 제한
		OutBounds.Min.X = FMath::Max(OutBounds.Min.X, AreaBounds.Min.X);
		OutBounds.Min.Y = FMath::Max(OutBounds.Min.Y, AreaBounds.Min.Y);
		OutBounds.Max.X = FMath::Min(OutBounds.Max.X, AreaBounds.Max.X);
		OutBounds.Max.Y = FMath::Min(OutBounds.Max.Y, AreaBounds.Max.Y);
	}
	if (!OutBounds.IsValid || OutBounds.GetExtent().X <= 1.0 || OutBounds.GetExtent().Y <= 1.0) return false;
	OutMaxAttempts = MaxSpawnAttempts;
	OutTraceHeight = TraceHeightAboveCity;
	return true;
}
bool ATBLevelManager::FindSafePlayerSpawnInternal(const ACharacter* Character, AActor* IgnoredActor, const TArray<AActor*>& IgnoredPlayers, const TArray<FVector>& ReservedLocations, FTransform& OutSpawnTransform) const
{
	UWorld* World = GetWorld();
	if (!World || !Character || !Character->GetCapsuleComponent()) return false;

	AActor* Floor = nullptr;
	FBox FloorBounds(ForceInit);
	int32 SearchAttempts = 0;
	float TraceHeight = 0.0f;
	if (!GetSpawnFloorSearchParameters(Floor, FloorBounds, SearchAttempts, TraceHeight)) return false;

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CityPlayerSpawn), false);
	Query.AddIgnoredActors(IgnoredPlayers);
	if (IsValid(IgnoredActor)) Query.AddIgnoredActor(IgnoredActor);
	for (int32 Attempt = 0; Attempt < SearchAttempts; ++Attempt)
	{
		const double X = FMath::FRandRange(FloorBounds.Min.X, FloorBounds.Max.X);
		const double Y = FMath::FRandRange(FloorBounds.Min.Y, FloorBounds.Max.Y);
		FHitResult Hit;
		const FVector Top(X, Y, FloorBounds.Max.Z + TraceHeight);
		const FVector Bottom(X, Y, FloorBounds.Min.Z - 1000.0);
		if (!World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_Visibility, Query) || Hit.GetActor() != Floor) continue;
		const FVector Location = Hit.ImpactPoint + FVector(0, 0, HalfHeight + 3.0f);
		bool bTooClose = false;
		for (const FVector& Reserved : ReservedLocations) bTooClose |= FVector::Dist2D(Location, Reserved) < MinimumPlayerSpawnDistance;
		for (TActorIterator<ATBPlayer> It(World); It && !bTooClose; ++It)
		{
			if (*It != IgnoredActor && !IgnoredPlayers.Contains(*It) && !It->IsDead()
				&& FVector::Dist2D(Location, It->GetActorLocation()) < MinimumPlayerSpawnDistance) bTooClose = true;
		}
		for (TActorIterator<ATBMonster> It(World); It && !bTooClose; ++It)
		{
			if (*It != IgnoredActor && FVector::Dist2D(Location, It->GetActorLocation()) < MinimumMonsterSpawnDistance) bTooClose = true;
		}
		if (bTooClose) continue;
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
		if (World->OverlapAnyTestByChannel(Location, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape,
			Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))) continue;
		const FVector Direction = FloorBounds.GetCenter() - Location;
		OutSpawnTransform = FTransform(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f), Location);
		return true;
	}
	return false;
}

void ATBLevelManager::OnRep_MatchStarted()
{
	UE_LOG(LogTemp, Log, TEXT("[TBLevel] Match started"));
	OnMatchStartedEvent.Broadcast();
}

// 자동 시작 ----------------------

void ATBLevelManager::InitializeAutoStart()
{
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (!GameMode)
	{
		return;
	}

	// 로비가 ServerTravel URL에 붙여 보낸 인원 (단독 PIE 등 옵션이 없으면 0)
	ExpectedPlayers = UGameplayStatics::GetIntOption(GameMode->OptionsString, TEXT("ExpectedPlayers"), 0);
	UE_LOG(LogTemp, Log, TEXT("[TBLevel] Options: %s / ExpectedPlayers=%d"), *GameMode->OptionsString, ExpectedPlayers);

	if (ExpectedPlayers <= 0)
	{
		return;   // 기존 방식 (호스트 START 버튼)
	}

	bAutoStartMode = true;
	OnRep_AutoStartMode();   // 호스트 위젯 갱신 (서버는 OnRep을 받지 않음)

	// 호스트는 이미 로그인한 상태, 클라들은 이후 재접속 → PostLogin으로 받음
	// Seamless Travel이면 PostLogin 대신 SeamlessTravelPlayerEvent로 도착
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ThisClass::HandlePostLogin);
	SeamlessTravelHandle = ATBGameModeBase::SeamlessTravelPlayerEvent.AddUObject(this, &ThisClass::HandlePostLogin);

	if (AutoStartTimeout > 0.0f)
	{
		GetWorldTimerManager().SetTimer(AutoStartTimeoutHandle, this, &ThisClass::HandleAutoStartTimeout, AutoStartTimeout, false);
	}
}

void ATBLevelManager::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// 같은 프로세스의 다른 월드(PIE 단일 프로세스) 이벤트는 무시
	if (!GameMode || GameMode->GetWorld() != GetWorld())
	{
		return;
	}

	TryAutoStart();
}

void ATBLevelManager::HandleAutoStartTimeout()
{
	UE_LOG(LogTemp, Warning, TEXT("[TBLevel] AutoStart timeout: 접속한 인원으로 시작합니다."));
	bForceAutoStart = true;
	TryAutoStart();   // 도시가 아직이면 HandleCityReady에서 다시 시도됨
}

void ATBLevelManager::TryAutoStart()
{
	if (!HasAuthority() || !bAutoStartMode || bMatchStarted || bSearchingForSpawn || !bLocalCityReady)
	{
		return;
	}

	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	const int32 NumPlayers = GameMode ? GameMode->GetNumPlayers() : 0;
	const int32 NumLoaded = CountLoadedPlayers();

	// 접속 인원이 다 찼고 + 접속한 전원이 로딩 완료를 보고해야 시작 (타임아웃이면 지금 인원으로 강제 시작)
	if ((NumPlayers < ExpectedPlayers || NumLoaded < NumPlayers) && !bForceAutoStart)
	{
		UE_LOG(LogTemp, Log, TEXT("[TBLevel] AutoStart 대기: 접속 %d / %d, 로딩 완료 %d"), NumPlayers, ExpectedPlayers, NumLoaded);
		return;
	}

	GetWorldTimerManager().ClearTimer(AutoStartTimeoutHandle);
	UE_LOG(LogTemp, Log, TEXT("[TBLevel] AutoStart: %d명(로딩 완료 %d명)으로 매치 시작"), NumPlayers, NumLoaded);
	StartMatch();
}

void ATBLevelManager::OnRep_AutoStartMode()
{
	OnAutoStartModeChangedEvent.Broadcast();
}

// 매치 시간 ----------------------

void ATBLevelManager::StartMatchTimer()
{
	if (!HasAuthority())
	{
		return;
	}

	// 클라와 같은 시계(서버 월드 시간) 기준으로 끝나는 시각 기록 → 복제는 이 값 하나
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	MatchEndServerTime = Now + MatchDurationSeconds;

	// 실제 종료 판정은 서버 타이머 하나만 (클라는 표시만)
	GetWorldTimerManager().SetTimer(MatchTimerHandle, this, &ThisClass::HandleMatchTimeUp, MatchDurationSeconds, false);
	GetWorldTimerManager().SetTimer(OutOfBoundsDamageTimer, this, &ThisClass::ApplyOutOfBoundsDamage, OutOfBoundsDamageInterval, true);
	UE_LOG(LogTemp, Log, TEXT("[TBLevel] Match timer: %.0fs"), MatchDurationSeconds);
}

void ATBLevelManager::ApplyOutOfBoundsDamage()
{
	if (!HasAuthority() || !bMatchStarted || bMatchEnded
		|| !FMath::IsFinite(OutOfBoundsDamagePerSecond) || OutOfBoundsDamagePerSecond <= 0.0f) return;

	AActor* Floor = nullptr;
	FBox SpawnBounds(ForceInit);
	int32 MaxAttempts = 0;
	float TraceHeight = 0.0f;
	if (!GetSpawnFloorSearchParameters(Floor, SpawnBounds, MaxAttempts, TraceHeight)) return;

	const FGameplayAttribute Blood = UTBAttributeSetBase::GetBloodAttribute();
	UGameplayEffect* DamageEffect = nullptr;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		ATBPlayer* Player = IsValid(Controller) ? Cast<ATBPlayer>(Controller->GetPawn()) : nullptr;
		if (!IsValid(Player) || Player->IsDead() || SpawnBounds.IsInsideOrOnXY(Player->GetActorLocation())) continue;

		UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
		if (!IsValid(ASC) || ASC->GetAvatarActor() != Player || !ASC->HasAttributeSetForAttribute(Blood)
			|| ASC->GetNumericAttribute(Blood) <= 0.0f || ASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable)) continue;

		if (!DamageEffect)
		{
			DamageEffect = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None, RF_Transient);
			DamageEffect->DurationPolicy = EGameplayEffectDurationType::Instant;
			FGameplayModifierInfo& Modifier = DamageEffect->Modifiers.AddDefaulted_GetRef();
			Modifier.Attribute = Blood;
			Modifier.ModifierOp = EGameplayModOp::Additive;
			Modifier.ModifierMagnitude = FScalableFloat(-OutOfBoundsDamagePerSecond * OutOfBoundsDamageInterval);
		}

		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddSourceObject(this);
		ASC->ApplyGameplayEffectToSelf(DamageEffect, 1.0f, Context);
	}
}

float ATBLevelManager::GetMatchRemainingSeconds() const
{
	if (!bMatchStarted)
	{
		return MatchDurationSeconds;
	}
	if (bMatchEnded)
	{
		return 0.0f;
	}

	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState || MatchEndServerTime <= 0.0)
	{
		// 종료 시각이 아직 복제되지 않은 순간
		return MatchDurationSeconds;
	}
	return FMath::Max(0.0f, static_cast<float>(MatchEndServerTime - GameState->GetServerWorldTimeSeconds()));
}

void ATBLevelManager::HandleMatchTimeUp()
{
	if (!HasAuthority() || !bMatchStarted || bMatchEnded)
	{
		return;
	}

	bMatchEnded = true;
	GetWorldTimerManager().ClearTimer(OutOfBoundsDamageTimer);

	// 대기 중인 리스폰 취소 (종료 후 부활 방지)
	for (auto& Entry : PlayerRespawns)
	{
		GetWorldTimerManager().ClearTimer(Entry.Value.Timer);
	}
	PlayerRespawns.Reset();

	ATBPlayerState* Winner = FindMatchWinner();
	MatchWinner = Winner;

	// 맵 이동 후 로비 엔딩에서 쓸 결과 보관 (GameInstance는 맵이 바뀌어도 유지)
	if (UTBMatchResultSubsystem* Results = GetGameInstance()->GetSubsystem<UTBMatchResultSubsystem>())
	{
		AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
		const int32 PlayerCount = GameMode ? GameMode->GetNumPlayers() : 0;
		if (Winner)
		{
			Results->SaveResult(Winner, Winner->GetMatchStats().MatchScore, PlayerCount);
		}
		else
		{
			Results->Clear();
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[TBLevel] Match ended. Winner: %s"), Winner ? *Winner->GetPlayerName() : TEXT("None"));

	// 서버(호스트)는 OnRep을 자동으로 받지 않음
	OnRep_MatchEnded();
	ForceNetUpdate();

	if (!LobbyMapPath.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(ReturnToLobbyHandle, this, &ThisClass::ReturnToLobby, FMath::Max(0.01f, ReturnToLobbyDelay), false);
	}
}

ATBPlayerState* ATBLevelManager::FindMatchWinner() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState)
	{
		return nullptr;
	}

	// 리더보드와 같은 기준(FTBMatchStats::RanksAbove)이라 리더보드 1위 = 승자
	ATBPlayerState* Best = nullptr;
	for (APlayerState* PS : GameState->PlayerArray)
	{
		ATBPlayerState* TBPS = Cast<ATBPlayerState>(PS);
		if (!IsValid(TBPS) || TBPS->IsInactive() || TBPS->IsOnlyASpectator())
		{
			continue;
		}
		if (!Best || TBPS->GetMatchStats().RanksAbove(Best->GetMatchStats()))
		{
			Best = TBPS;
		}
	}
	return Best;
}

void ATBLevelManager::ReturnToLobby()
{
	if (!HasAuthority())
	{
		return;
	}

	// 로비 엔딩이 접속 인원을 기다릴 수 있게 인원 전달 (전장 자동 시작과 같은 방식)
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	const int32 PlayerCount = GameMode ? GameMode->GetNumPlayers() : 0;
	const FString TravelURL = FString::Printf(TEXT("%s?listen?ExpectedPlayers=%d"), *LobbyMapPath, PlayerCount);

	UE_LOG(LogTemp, Log, TEXT("[TBLevel] ServerTravel: %s"), *TravelURL);
	GetWorld()->ServerTravel(TravelURL);
}

void ATBLevelManager::OnRep_MatchEnded()
{
	// 호스트·클라 각자 기록 → 로비로 돌아가면 직업 선택 창을 다시 띄우지 않음
	if (UTBMatchResultSubsystem* Results = GetGameInstance()->GetSubsystem<UTBMatchResultSubsystem>())
	{
		Results->MarkReturningFromMatch();
	}

	// 시간 종료 순간부터 로비 이동까지 내 조작을 막고 화면을 어둡게 (맵 이동 시 PlayerController가 새로 생겨 자동 해제)
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (APawn* Pawn = PC->GetPawn())
		{
			Pawn->DisableInput(PC);
		}
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FMath::Max(0.1f, ReturnToLobbyDelay), FLinearColor::Black, false, true);
		}
	}

	OnMatchEndedEvent.Broadcast();
}
