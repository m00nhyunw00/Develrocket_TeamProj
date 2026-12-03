#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/TBClassChangeTypes.h"
#include "TBLobbyManager.generated.h"

class AGameModeBase;
class ACameraActor;
class ATBLobbyStartCutscene;
class AController;
class UAnimMontage;
class UCameraShakeBase;
class USoundBase;
class APlayerController;
class APlayerState;
class UTBCharacterClassData;

// 로비 준비 목록 한 줄
USTRUCT()
struct FTBLobbyReadyEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerState> PlayerState;

	UPROPERTY()
	bool bReady = false;
	
	// 선택한 직업
	UPROPERTY()
	TObjectPtr<const UTBCharacterClassData> ClassData;
	
	// 서버 전용 연타 방지
	double LastClassChangeTime = -1000.0;
};

// 위젯이 구독할 로컬 알림 
DECLARE_MULTICAST_DELEGATE(FOnTBLobbyChanged);

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBLobbyManager : public AActor
{
	GENERATED_BODY()

public:
	ATBLobbyManager();
	void ToggleReady(APlayerState* PlayerState);
	bool CanStartGame() const;
	void StartGame();

	const TArray<FTBLobbyReadyEntry>& GetEntries() const { return Entries; }
	int32 GetReadyCount() const;
	int32 GetMinPlayersToStart() const { return MinPlayersToStart; }

	// [모든 머신] 이 플레이어가 준비완료인지 (복제된 Entries 기준, 목록에 없으면 false)
	bool IsPlayerReady(const APlayerState* PlayerState) const;

	FOnTBLobbyChanged OnLobbyChangedEvent;
	
	// [서버] 직업 변경 결재: 규칙 확인 + 장부 기록(직업, 준비 해제)
	// 실제 교체(GAS 정리, 폰 재스폰)는 요청자가 승인 후 진행
	ETBClassChangeResult ApproveClassChange(APlayerState* PlayerState, const UTBCharacterClassData* NewClassData);

	const TArray<TObjectPtr<UTBCharacterClassData>>& GetAvailableClasses() const { return AvailableClasses; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 게임 시작 최소 인원
	UPROPERTY(EditInstanceOnly, Category = "Lobby", meta = (ClampMin = "1"))
	int32 MinPlayersToStart = 4;

	// 로비에서 Battlefield 이동
	UPROPERTY(EditInstanceOnly, Category = "Lobby")
	FString BattlefieldMapPath = TEXT("/Game/_Game/Maps/L_Battlefield");

	// 로비에서 고를 수 있는 직업
	UPROPERTY(EditInstanceOnly, Category = "Lobby|Class")
	TArray<TObjectPtr<UTBCharacterClassData>> AvailableClasses;

	UPROPERTY(EditInstanceOnly, Category = "Lobby|Class", meta = (ClampMin = "0.0", Units = "s"))
	float ClassChangeCooldown = 0.5f;

	// 시작 컷신 ----------------------
	// 흐름: 시작 → 카메라 전환 + 두 NPC(준비/시작) 몽타주 → 쾅(흔들림·섬광·소리)
	//       → (ExitCutscene) 카메라 180도 회전 → 문 열림 → 문 밖으로 전진 → 검은 화면 → 전장 이동

	// 컷신 카메라 (비우면 각자 현재 시점 유지)
	UPROPERTY(EditInstanceOnly, Category = "Lobby|StartCutscene")
	TObjectPtr<ACameraActor> StartCutsceneCamera;

	// 쾅 이후 연출 (비우면 쾅 뒤 바로 검은 화면)
	UPROPERTY(EditInstanceOnly, Category = "Lobby|StartCutscene")
	TObjectPtr<ATBLobbyStartCutscene> ExitCutscene;

	UPROPERTY(EditInstanceOnly, Category = "Lobby|StartCutscene", meta = (ClampMin = "0.0", Units = "s"))
	float CameraBlendTime = 0.6f;

	// 준비 NPC와 시작 NPC가 함께 재생할 몽타주 (기본 Recall_Montage)
	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene")
	TObjectPtr<UAnimMontage> StartCutsceneMontage;

	// 쾅 시점 = 몽타주 길이 + 이 값 (음수면 몽타주가 끝나기 전에 쾅)
	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene", meta = (Units = "s"))
	float BoomTimeOffset = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene")
	TSubclassOf<UCameraShakeBase> BoomCameraShake;

	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene", meta = (ClampMin = "0.0"))
	float BoomShakeScale = 1.0f;

	// 비우면 소리 없음
	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene")
	TObjectPtr<USoundBase> BoomSound;

	// 쾅 순간 하얀 섬광이 사라지는 시간
	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene", meta = (ClampMin = "0.0", Units = "s"))
	float BoomFlashTime = 0.3f;

	// 쾅 이후 검은 화면으로 어두워지기 시작할 때까지
	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutDelay = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Lobby|StartCutscene", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.5f;

private:
	// [모든 머신] 시작 컷신 재생 (서버가 StartGame에서 호출)
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayStartCutscene();

	// [로컬] 쾅: 흔들림 + 소리 + 섬광, 이어서 검은 화면
	void PlayLocalBoom();
	void PlayLocalFadeOut();

	// [서버] 컷신이 끝나면 전장으로 이동
	void TravelToBattlefield();

	// 몽타주 길이 기준 쾅 시점 (서버·클라 같은 값으로 계산)
	float GetBoomTime() const;

	FTimerHandle StartCutsceneBoomTimer;
	FTimerHandle StartCutsceneFadeTimer;
	FTimerHandle StartCutsceneTravelTimer;

	void HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	void HandleLogout(AGameModeBase* GameMode, AController* Exiting);
	
	void AddEntry(APlayerState* PlayerState);
	void RemoveEntry(APlayerState* PlayerState);
	FTBLobbyReadyEntry* FindEntry(const APlayerState* PlayerState);
	
	void NotifyChanged();

	UFUNCTION()
	void OnRep_Entries();

	UPROPERTY(ReplicatedUsing = OnRep_Entries)
	TArray<FTBLobbyReadyEntry> Entries;

	// 맵 이동 중복 방지
	bool bTravelStarted = false;

	FDelegateHandle PostLoginHandle;
	FDelegateHandle SeamlessTravelHandle;   // 전장에서 Seamless Travel로 돌아온 플레이어 (PostLogin 대신)
	FDelegateHandle LogoutHandle;
};