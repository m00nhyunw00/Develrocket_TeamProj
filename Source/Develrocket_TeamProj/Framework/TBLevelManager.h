#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ActiveGameplayEffectHandle.h"
#include "Data/TBPowerGaugeSettings.h"
#include "Framework/TBSpawnPoolData.h"
#include "TBLevelManager.generated.h"

class ACityLayoutCoordinator;
class ACharacter;
class UTBSpawnManagerComponent;
class UDaySystemComponent;
class UTBSpawnPoolDataAsset;
class AGameModeBase;
class APlayerController;
class ATBPlayerState;
class ATBPlayer;
class ATBCharacterBase;
class APlayerState;

// 위젯이 구독할 로컬 알림 (일반 멀티캐스트)
DECLARE_MULTICAST_DELEGATE(FOnTBLocalCityReady);
DECLARE_MULTICAST_DELEGATE(FOnTBMatchStarted);
DECLARE_MULTICAST_DELEGATE(FOnTBSpawnSearchChanged);
DECLARE_DYNAMIC_DELEGATE_OneParam(FTBSpawnLocationReady, FTransform, SpawnTransform);
DECLARE_MULTICAST_DELEGATE(FOnTBAutoStartModeChanged);
DECLARE_MULTICAST_DELEGATE(FOnTBMatchEnded);

USTRUCT()
struct FTBPendingSpawnRequest
{
	GENERATED_BODY()
	UPROPERTY() TSubclassOf<ACharacter> CharacterClass;
	UPROPERTY() TWeakObjectPtr<AActor> IgnoredActor;
	UPROPERTY() FTBSpawnLocationReady OnReady;
};

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBLevelManager : public AActor
{
	GENERATED_BODY()
	
public:
	ATBLevelManager();

	// 이전 레벨 인스턴스의 설정을 보존합니다. 데이터 에셋이 지정되지 않을 때 사용합니다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Spawn|Pool", meta=(DisplayName="Legacy Spawn Pools"))
	TArray<FTBSpawnPoolEntry> SpawnPools;

	// 지정된 데이터 에셋은 기존 레벨 인스턴스 설정보다 우선합니다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Spawn|Pool")
	TObjectPtr<UTBSpawnPoolDataAsset> SpawnPoolDataAsset;

	// 서버의 현재 매치에서 사용하는 풀 설정 복사본과 액터 목록입니다.
	UPROPERTY(Transient)
	TArray<FTBSpawnPoolRuntime> RuntimeSpawnPools;

	// 데이터 에셋이 있으면 그 항목을, 없으면 이전 인스턴스 설정을 확인합니다.
	bool HasConfiguredSpawnPools() const;

	// 이 레벨 매니저의 런타임 풀을 참조해 스폰과 반환을 관리합니다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Spawn|Pool")
	TObjectPtr<UTBSpawnManagerComponent> SpawnManager;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Day System")
	TObjectPtr<UDaySystemComponent> DaySystem;
	
	// 플레이어와 몬스터가 공유할 바닥 액터, 범위 및 탐색 설정을 반환합니다.
	bool GetSpawnFloorSearchParameters(AActor*& OutFloor, FBox& OutBounds, int32& OutMaxAttempts, float& OutTraceHeight) const;
	bool HasSpawnArea() const { return IsValid(SpawnArea); }

	bool IsLocalCityReady() const { return bLocalCityReady; }

	// [서버] 한 플레이어가 전장 로딩 완료를 보고함 (ATBPlayerState::ServerReportMatchMapLoaded가 호출)
	void HandlePlayerMatchMapLoaded(APlayerState* PlayerState);
	bool IsMatchStarted() const { return bMatchStarted; }
	bool IsSearchingForSpawn() const { return bSearchingForSpawn; }
	const FTBPowerGaugeSettings& GetPowerGaugeSettings() const { return PowerGaugeSettings; }

	// 매치 시간 ----------------------

	bool IsMatchEnded() const { return bMatchEnded; }
	float GetMatchDurationSeconds() const { return MatchDurationSeconds; }

	// 남은 시간 (서버·클라 공용). 복제된 종료 시각 - 서버 시계로 각자 계산
	float GetMatchRemainingSeconds() const;

	// 시간 종료 시 정해진 1등 (종료 전에는 nullptr)
	APlayerState* GetMatchWinner() const { return MatchWinner; }

	FOnTBMatchEnded OnMatchEndedEvent;

	// 호스트(서버)의 START버튼이 호출
	bool StartMatch();

	void RecordPlayerDeath(ATBPlayerState& Victim, ATBPlayerState* Killer, const FVector& DeathLocation);
	void QueuePlayerRespawn(ATBPlayer& DeadPawn, FActiveGameplayEffectHandle DeathEffect);
	void RecordMonsterKill(ATBPlayerState& Killer, int32 KillRewardScore, const FVector& DeathLocation);
	bool RecordCitizenElimination(ATBPlayerState& Killer, int32 Score, const FVector& DeathLocation);

	// 서버에서 호출. 리스폰할 캐릭터 클래스의 캡슐을 기준으로 위치 탐색.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="City|Player Spawn")
	bool FindSafePlayerSpawn(TSubclassOf<ACharacter> CharacterClass, AActor* IgnoredActor, FTransform& OutSpawnTransform) const;

	// 리스폰 위치를 찾을 때까지 재시도하고 성공 시 콜백 호출
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="City|Player Spawn")
	bool RequestSafePlayerSpawn(TSubclassOf<ACharacter> CharacterClass, AActor* IgnoredActor, FTBSpawnLocationReady OnReady);
	
	// 로비를 거쳐 들어와 자동 시작하는 매치인지 (위젯이 START 버튼 대신 대기 문구 표시)
	bool IsAutoStartMode() const { return bAutoStartMode; }

	FOnTBAutoStartModeChanged OnAutoStartModeChangedEvent;
	
	FOnTBLocalCityReady OnLocalCityReadyEvent;
	FOnTBMatchStarted OnMatchStartedEvent;
	FOnTBSpawnSearchChanged OnSpawnSearchChangedEvent;
	
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditInstanceOnly, Category = "Combat")
	FTBPowerGaugeSettings PowerGaugeSettings;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn", meta=(ClampMin="0.0", Units="cm"))
	float MinimumPlayerSpawnDistance = 3000.0f;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn", meta=(ClampMin="0.0", Units="cm"))
	float MinimumMonsterSpawnDistance = 3000.0f;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn", meta=(ClampMin="1"))
	int32 MaxSpawnAttempts = 100;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn", meta=(ClampMin="0.1", Units="s"))
	float SpawnRetryInterval = 1.0f;

	UPROPERTY(EditInstanceOnly, Category="Match|Respawn", meta=(ClampMin="0.0", Units="s"))
	float PlayerRespawnDelay = 3.0f;

	// 매치 시작 순간 모든 플레이어에게 주는 무적 시간 (0이면 부여 안 함)
	UPROPERTY(EditInstanceOnly, Category="Match|Invulnerability", meta=(ClampMin="0.0", Units="s"))
	float MatchStartInvulnerabilityDuration = 5.0f;

	// 부활 직후 주는 무적 시간 (0이면 부여 안 함)
	UPROPERTY(EditInstanceOnly, Category="Match|Invulnerability", meta=(ClampMin="0.0", Units="s"))
	float RespawnInvulnerabilityDuration = 5.0f;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn")
	TObjectPtr<AActor> SpawnFloor;

	// Floor와 별도로 스폰 후보의 XY 범위를 지정하는 액터
	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn")
	TObjectPtr<AActor> SpawnArea;

	// 스폰 범위 밖에 있는 플레이어의 초당 혈액 피해량 (0이면 비활성화)
	UPROPERTY(EditInstanceOnly, Category="City|Boundary Damage", meta=(ClampMin="0.0", DisplayName="Out of Bounds Damage Per Second"))
	float OutOfBoundsDamagePerSecond = 5.0f;

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn")
	FName SpawnFloorTag = TEXT("CityFloor");

	UPROPERTY(EditInstanceOnly, Category="City|Player Spawn", meta=(ClampMin="0.0", Units="cm"))
	float TraceHeightAboveCity = 10000.0f;
	
	UPROPERTY(EditInstanceOnly, Category="Match|AutoStart", meta=(ClampMin="0.0", Units="s"))
	float AutoStartTimeout = 30.0f;

	UPROPERTY(EditInstanceOnly, Category = "Match|Scoring", meta = (ClampMin = "0"))
	int32 PointsPerPlayerKill = 100;

	UPROPERTY(EditInstanceOnly, Category = "Match|Scoring", meta = (ClampMin = "0"))
	int32 PointsPerMonsterKill = 25;

	// 한 판 길이
	UPROPERTY(EditAnywhere, Category = "Match|Time", meta = (ClampMin = "10.0", Units = "s"))
	float MatchDurationSeconds = 360.0f;

	// 시간 종료 후 로비로 돌아가기까지 대기
	UPROPERTY(EditAnywhere, Category = "Match|Time", meta = (ClampMin = "0.0", Units = "s"))
	float ReturnToLobbyDelay = 2.0f;

	// 시간 종료 후 돌아갈 로비 맵 (비우면 이동하지 않음)
	UPROPERTY(EditAnywhere, Category = "Match|Time")
	FString LobbyMapPath = TEXT("/Game/_Game/Maps/L_MatchWait");

private:
	// Coordinator의 OnLocalCityReady는 Dynamic(Seed, Revision) -> 시그니처를 맞춰야 함
	UFUNCTION()
	void HandleCityReady(int32 Seed, int32 Revision);
	
	UFUNCTION()
	void OnRep_MatchStarted();

	UFUNCTION()
	void OnRep_SearchingForSpawn();

	// 매치 시간 ----------------------

	void StartMatchTimer();     // [서버] 매치 시작 순간 한 번
	void ApplyOutOfBoundsDamage();
	void HandleMatchTimeUp();   // [서버] 시간 종료 → 점수 동결, 1등 결정, 결과 저장
	void ReturnToLobby();       // [서버] 로비로 ServerTravel
	ATBPlayerState* FindMatchWinner() const;

	UFUNCTION()
	void OnRep_MatchEnded();

	// 남은 시간 대신 "끝나는 서버 시각"을 한 번만 복제 → 클라가 매 프레임 직접 계산
	UPROPERTY(Replicated)
	double MatchEndServerTime = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_MatchEnded)
	bool bMatchEnded = false;

	UPROPERTY(Replicated)
	TObjectPtr<APlayerState> MatchWinner;

	FTimerHandle MatchTimerHandle;
	FTimerHandle OutOfBoundsDamageTimer;
	FTimerHandle ReturnToLobbyHandle;
	// 도시 생성 완료 시 서버에서 설정을 런타임 풀에 한 번 복사합니다.
	void InitializeSpawnPools();
	bool bSpawnPoolsInitialized = false;
	void RetryMatchSpawn();
	void RetryPendingSpawns();
	void TryRespawnPlayer(TWeakObjectPtr<APlayerController> Controller);

	// [서버] 매치 시작·부활 순간 처리: 시간제 무적 + 스폰 연출(GameplayCue.Player.Spawn, 모든 클라에서 1회 재생)
	void HandlePlayerSpawned(ATBCharacterBase& Character, float InvulnerabilityDuration);

	struct FPlayerRespawnRequest
	{
		TWeakObjectPtr<ATBPlayer> DeadPawn;
		TWeakObjectPtr<ATBPlayerState> PlayerState;
		FActiveGameplayEffectHandle DeathEffect;
		FTimerHandle Timer;
	};

	TMap<TWeakObjectPtr<APlayerController>, FPlayerRespawnRequest> PlayerRespawns;

	bool PlacePlayersAroundCity();
	bool FindSafePlayerSpawnInternal(const ACharacter* Character, AActor* IgnoredActor, const TArray<AActor*>& IgnoredPlayers, const TArray<FVector>& ReservedLocations, FTransform& OutSpawnTransform) const;
	
	UPROPERTY(ReplicatedUsing=OnRep_MatchStarted)
	bool bMatchStarted = false;

	UPROPERTY(ReplicatedUsing=OnRep_SearchingForSpawn)
	bool bSearchingForSpawn = false;

	UPROPERTY(Transient)
	TArray<FTBPendingSpawnRequest> PendingSpawnRequests;
	FTimerHandle MatchSpawnRetryTimer;
	FTimerHandle PendingSpawnRetryTimer;
	int32 MatchRetryCount = 0;
	int32 PendingRetryCount = 0;
	
	bool bLocalCityReady = false;
	
	// 자동 시작 ----------------------

	// [서버] ServerTravel URL의 ExpectedPlayers 옵션을 읽어 자동 시작 모드 설정
	void InitializeAutoStart();
	// [서버] 조건이 맞으면 StartMatch (도시 준비 / 접속 / 타임아웃 때 호출)
	void TryAutoStart();
	void HandleAutoStartTimeout();
	void HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);

	// [로컬] 이 머신의 도시 생성이 끝나면 내 PlayerState로 서버에 보고
	// 클라는 PlayerState 복제가 늦을 수 있어 생길 때까지 짧게 재시도
	void ReportLocalMatchMapLoaded();
	FTimerHandle ReportLoadedRetryTimer;

	// [서버] 접속자 중 로딩 완료를 보고한 인원
	int32 CountLoadedPlayers() const;

	UFUNCTION()
	void OnRep_AutoStartMode();

	UPROPERTY(ReplicatedUsing=OnRep_AutoStartMode)
	bool bAutoStartMode = false;

	int32 ExpectedPlayers = 0;      // 서버 전용
	bool bForceAutoStart = false;   // 타임아웃 후 인원 조건 무시
	FTimerHandle AutoStartTimeoutHandle;
	FDelegateHandle PostLoginHandle;
	FDelegateHandle SeamlessTravelHandle;   // 로비에서 Seamless Travel로 넘어온 플레이어 (PostLogin 대신)
};
