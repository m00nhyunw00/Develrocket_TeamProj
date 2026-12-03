#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBLobbyEndingDirector.generated.h"

class ALevelSequenceActor;
class APlayerState;
class ATBLoreNPC;
class ATBPlayer;
class UAnimMontage;
class UAnimationAsset;
class USkeletalMeshComponent;
class ULevelSequence;
class ULevelSequencePlayer;
class UTBDialogueWidget;
class UNiagaraSystem;
class USoundBase;

// 1등 플레이어가 할 동작
UENUM(BlueprintType)
enum class ETBEndingWinnerAction : uint8
{
	None,
	Victim,     // 흡혈당하는 동작
	Collapse    // 쓰러짐 (마지막 프레임에서 멈춤)
};

// 시퀀스 시간에 맞춰 실행할 연출 한 개 (대사 / NPC 몽타주 / 1등 동작 중 채워진 것만 실행)
USTRUCT(BlueprintType)
struct FTBEndingCue
{
	GENERATED_BODY()

	// 시퀀스 시작 기준 초
	UPROPERTY(EditAnywhere, Category = "Ending", meta = (ClampMin = "0.0", Units = "s"))
	float Time = 0.0f;

	// 자막. {Player} 는 1등 이름으로 바뀜. 비우면 자막 변경 없음
	UPROPERTY(EditAnywhere, Category = "Ending", meta = (MultiLine = true))
	FText Line;

	// 자막과 함께 재생할 LoreNPC 음성 (다음 Cue 전에 끝나도록 Time 간격을 음성 길이 이상으로)
	UPROPERTY(EditAnywhere, Category = "Ending")
	TObjectPtr<USoundBase> Voice;

	// LoreNPC가 재생할 몽타주 (흡혈, 입맛 다시기 등)
	UPROPERTY(EditAnywhere, Category = "Ending")
	TObjectPtr<UAnimMontage> NPCMontage;

	UPROPERTY(EditAnywhere, Category = "Ending")
	ETBEndingWinnerAction WinnerAction = ETBEndingWinnerAction::None;

	// 1등 목(WinnerBloodBone)에 붙여 터뜨릴 이펙트 (물어뜯는 순간의 피 분출 등)
	UPROPERTY(EditAnywhere, Category = "Ending")
	TArray<TObjectPtr<UNiagaraSystem>> WinnerBloodEffects;
};

// 캐릭터마다 스켈레톤이 달라서 1등 몽타주는 직업(폰 클래스)별로 지정
USTRUCT(BlueprintType)
struct FTBEndingWinnerMontages
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Ending")
	TObjectPtr<UAnimMontage> VictimMontage;

	UPROPERTY(EditAnywhere, Category = "Ending")
	TObjectPtr<UAnimMontage> CollapseMontage;
};

// 엔딩 시작 정보 (서버 → 모든 클라)
USTRUCT()
struct FTBEndingState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerState> Winner;

	// 모든 클라가 같은 순간에 시작하도록 서버 시계 기준 시작 시각
	UPROPERTY()
	double StartServerTime = 0.0;

	UPROPERTY()
	bool bActive = false;
};

/**
 * 로비 엔딩 컷신 연출 담당 (L_MatchWait에 하나 배치)
 * - 전장에서 시간이 끝나면 UTBMatchResultSubsystem에 1등이 저장된 채로 로비로 이동
 * - [서버] 인원이 모이면 1등을 이 액터 위치로 옮기고 시작 시각을 복제
 * - [각 클라] 같은 시각에 레벨 시퀀스(카메라·LoreNPC 이동·페이드)를 재생하고
 *   Cues 시간표대로 자막·몽타주를 실행
 * - 시퀀스는 이 액터 Transform을 원점으로 재생 → 액터를 옮기면 연출 전체가 따라옴
 *   (시퀀스 제작 기준: 원점 = 1등이 서는 자리, +X = 1등이 바라보는 방향)
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBLobbyEndingDirector : public AActor
{
	GENERATED_BODY()

public:
	// 이 화면에서 엔딩(1등 발표) 연출이 시작된 순간
	FSimpleMulticastDelegate OnLocalPlaybackStarted;

	ATBLobbyEndingDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 설정 ----------------------

	UPROPERTY(EditAnywhere, Category = "Ending")
	TObjectPtr<ULevelSequence> EndingSequence;

	// 시퀀스 안에서 움직일 LoreNPC (레벨에 배치된 것)
	UPROPERTY(EditInstanceOnly, Category = "Ending")
	TObjectPtr<ATBLoreNPC> LoreNPC;

	// 시퀀스의 LoreNPC 바인딩 이름 → 실행 시 위 LoreNPC로 연결
	UPROPERTY(EditAnywhere, Category = "Ending")
	FString LoreNPCBindingName = TEXT("LoreNPC");

	UPROPERTY(EditAnywhere, Category = "Ending")
	TSubclassOf<UTBDialogueWidget> DialogueWidgetClass;

	UPROPERTY(EditAnywhere, Category = "Ending", meta = (TitleProperty = "Line"))
	TArray<FTBEndingCue> Cues;

	// 폰 클래스별 1등 몽타주 (부모 클래스로 찾아 올라감, 없으면 Default)
	UPROPERTY(EditAnywhere, Category = "Ending|Winner")
	TMap<TSubclassOf<ATBPlayer>, FTBEndingWinnerMontages> WinnerMontagesByClass;

	UPROPERTY(EditAnywhere, Category = "Ending|Winner")
	FTBEndingWinnerMontages DefaultWinnerMontages;

	// 로비 입장 인원을 기다리는 최대 시간 (넘으면 들어온 인원으로 시작)
	UPROPERTY(EditAnywhere, Category = "Ending|Start", meta = (ClampMin = "0.0", Units = "s"))
	float PlayerWaitTimeout = 15.0f;

	// 시작 시각을 복제한 뒤 실제 재생까지 여유 (복제 지연 흡수)
	UPROPERTY(EditAnywhere, Category = "Ending|Start", meta = (ClampMin = "0.0", Units = "s"))
	float StartDelay = 1.5f;

	// LoreNPC 돌아보기 ----------------------

	// 시퀀스 시작 후 LoreNPC가 1등 쪽으로 몸을 돌리기 시작하는 시각
	UPROPERTY(EditAnywhere, Category = "Ending|LoreNPC", meta = (ClampMin = "0.0", Units = "s"))
	float NPCTurnStartTime = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Ending|LoreNPC", meta = (ClampMin = "1.0", Units = "deg"))
	float NPCTurnSpeed = 150.0f;

	// 메시가 바라보는 방향 = 메시 컴포넌트 Yaw + 이 값 (BoundedWidow는 PIE 확인 결과 -90이 정면)
	// NPC가 1등을 보지 않고 옆이나 뒤를 보면 이 값을 0 / 180 / -90으로 바꿔 맞춤
	UPROPERTY(EditAnywhere, Category = "Ending|LoreNPC", meta = (Units = "deg"))
	float NPCMeshForwardYawOffset = -90.0f;

	// LoreNPC가 Cue 애니(흡혈 등)를 재생하는 동안 액터에 더할 회전
	// 현재 흡혈 애니(AS_LoreNPC_LiftBite)는 LoreNPC 대기 애니를 바탕으로 만들어 정면이 같으므로 0
	// 다른 캐릭터 애니를 리타깃해 정면이 반대(BoundedWidow는 표준 +Y와 반대)인 애니를 쓴다면 180
	UPROPERTY(EditAnywhere, Category = "Ending|LoreNPC", meta = (Units = "deg"))
	float NPCCueAnimYawOffset = 0.0f;

	// 흡혈 정렬 ----------------------
	// LoreNPC(약 2m)와 1등의 키가 달라 애니만으로는 입과 목이 맞지 않음
	// → 흡혈하는 동안 1등을 움직여(필요하면 들어 올려) 1등 목을 LoreNPC 입 위치에 붙임

	// LoreNPC 머리 본 (BoundedWidow = Biped 이름)
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align")
	FName NPCHeadBone = TEXT("Head");

	// 머리 본 기준 입 위치 (X = NPC 정면, Y = NPC 오른쪽, Z = 위, cm)
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align")
	FVector NPCMouthOffset = FVector(10.0f, 0.0f, -6.0f);

	// 1등 목 본 (앞에서부터 찾음)
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align")
	TArray<FName> WinnerNeckBones = { TEXT("neck_02"), TEXT("neck_01"), TEXT("head") };

	// Cue의 피 이펙트를 붙일 1등 본 (물리는 목)
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align")
	FName WinnerBloodBone = TEXT("neck_02");

	// 1등이 입 위치를 따라가는 속도 (클수록 바로 붙음)
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align", meta = (ClampMin = "0.1"))
	float DrainAlignSpeed = 7.0f;

	// 쓰러질 때 원래 높이로 내려오는 속도
	UPROPERTY(EditAnywhere, Category = "Ending|Drain Align", meta = (ClampMin = "0.1"))
	float DrainReleaseSpeed = 5.0f;

	// 끝난 뒤 재시작 ----------------------

	// 시퀀스가 끝나기 이 시간 전(화면이 완전히 검을 때) 서버가 모든 플레이어를 PlayerStart에 다시 스폰
	UPROPERTY(EditAnywhere, Category = "Ending|Restart", meta = (ClampMin = "0.0", Units = "s"))
	float RespawnLeadTime = 0.6f;

	// 컷신이 끝난 뒤 검은 화면에서 밝아지는 시간
	UPROPERTY(EditAnywhere, Category = "Ending|Restart", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInAfterEnding = 1.0f;

private:
	void RespawnAllPlayers();   // [서버]
	void UpdateNPCTurn(float DeltaSeconds, double SequenceTime);
	void StartDrainAlign();
	void ReleaseDrainAlign();
	void UpdateDrainAlign(float DeltaSeconds);
	void RestoreWinnerMovement();
	void EnsureDialogueWidget();
	// [서버] ----------------------

	void HandleWaitTimeout();
	void TryBeginEnding();
	void PlaceWinnerOnStage(ATBPlayer& WinnerPawn) const;

	// [각 클라] ----------------------

	UFUNCTION()
	void OnRep_EndingState();

	void ScheduleLocalPlayback();
	void StartLocalPlayback();
	void StopLocalPlayback();
	void RunCue(const FTBEndingCue& Cue);
	void PlayWinnerAction(ETBEndingWinnerAction Action);
	const FTBEndingWinnerMontages& FindWinnerMontages(const ATBPlayer& WinnerPawn) const;
	void BindLoreNPC(ALevelSequenceActor& SequenceActor) const;
	void SetOtherPlayersHidden(bool bHide);
	FText FormatLine(const FText& Line) const;

	// 컷신 동안 HUD·상호작용 프롬프트를 숨기고 내 폰 입력을 막음 (시작 시각을 받는 즉시 진입)
	void EnterLocalCinematicMode();
	void ExitLocalCinematicMode();

	// 몽타주 대신 애니메이션을 직접 재생 (ABP의 팔·무기 레이어를 거치지 않음)
	// 메시를 단일 애니 모드로 바꾸고, 원래 상태는 RestoreCinematicAnims에서 복구
	void PlayCinematicAnim(USkeletalMeshComponent* Mesh, const UAnimMontage* Montage, bool bRestoreWhenDone);
	void RestoreCinematicAnim(USkeletalMeshComponent* Mesh);
	void RestoreCinematicAnims();
	float GetSequenceDurationSeconds() const;

	UFUNCTION()
	void HandleSequenceFinished();

	UPROPERTY(ReplicatedUsing = OnRep_EndingState)
	FTBEndingState EndingState;

	// 재생 소유 시퀀스 액터 (Replicate Playback) ----------------------
	// [서버] 엔딩 시퀀스 액터를 하나 만들어 Replicate Playback으로 재생, 클라는 이 액터의 재생 위치를 따라감
	// 바인딩(LoreNPC)과 원점(인스턴스 데이터)은 복제되지 않아 각 화면에서 따로 설정
	UPROPERTY(Replicated)
	TObjectPtr<ALevelSequenceActor> ReplicatedSequenceActor;

	void CreateServerSequenceActor();
	void ServerPlaySequence();
	UFUNCTION()
	void HandleServerSequenceFinished();
	void DestroyServerSequenceActor();
	void ConfigureSequenceActorLocally(ALevelSequenceActor& InSequenceActor) const;

	FTimerHandle ServerPlayHandle;
	FTimerHandle ServerCleanupHandle;
	FTimerHandle LocalFinishHandle;

	// 복제 액터를 끝내 받지 못해 이 화면에서 직접 만든 시퀀스로 재생 중인지 (예전 방식, 비상용)
	bool bUsingLocalFallback = false;

	// 서버 전용
	int32 ExpectedPlayers = 0;
	bool bForceStart = false;
	bool bWinnerClassRespawnRequested = false;   // 1등을 전장 직업으로 다시 스폰했는지 (한 번만)
	FTimerHandle WaitTimeoutHandle;
	FTimerHandle StartPollHandle;   // 인원·1등 폰이 준비될 때까지 주기적으로 확인
	FTimerHandle RespawnHandle;

	// 흡혈 정렬 상태 (로컬)
	enum class EDrainAlignState : uint8 { None, Attached, Releasing };
	EDrainAlignState DrainAlignState = EDrainAlignState::None;
	FVector WinnerGroundLocation = FVector::ZeroVector;   // 들어 올리기 전 위치
	bool bWinnerMovementDisabled = false;

	// LoreNPC가 Cue 애니 재생 중이라 NPCCueAnimYawOffset만큼 돌려 둔 상태
	bool bNPCCueAnimRotated = false;
	float GetNPCFacingYawOffset() const { return NPCMeshForwardYawOffset + (bNPCCueAnimRotated ? NPCCueAnimYawOffset : 0.0f); }
	void SetNPCCueAnimRotated(bool bRotated);

	// LoreNPC 원래 회전 (컷신이 끝나면 복구)
	bool bNPCRotationSaved = false;
	FRotator NPCOriginalRotation = FRotator::ZeroRotator;

	// 로컬 재생
	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> SequencePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<UTBDialogueWidget> DialogueWidget;

	TWeakObjectPtr<ATBPlayer> WinnerPawn;
	TArray<TWeakObjectPtr<AActor>> HiddenPlayers;
	int32 NextCueIndex = 0;
	bool bLocalPlaying = false;
	bool bLocalFinished = false;
	int32 WinnerPawnRetryCount = 0;
	FTimerHandle LocalStartHandle;
	bool bLocalCinematicMode = false;

	// 단일 애니 모드로 바꾼 메시의 원래 상태
	struct FCinematicAnimRestore
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		bool bWasAnimBlueprint = false;
		TWeakObjectPtr<UAnimationAsset> PreviousAnim;   // 원래 단일 애니 모드였을 때 재생하던 애니
		bool bPreviousLooping = true;
		FTimerHandle RestoreTimer;
	};
	TArray<FCinematicAnimRestore> CinematicAnimRestores;
};
