#include "Framework/TBLobbyEndingDirector.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/TBCharacterClassData.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/TBGameModeBase.h"
#include "Framework/TBMatchResultSubsystem.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "Net/UnrealNetwork.h"
#include "NPC/TBLoreNPC.h"
#include "TimerManager.h"
#include "UI/Dialogue/TBDialogueWidget.h"
#include "UI/TBPlayerHUD.h"

namespace
{
	constexpr float StartPollInterval = 0.5f;
	constexpr float WinnerPawnRetryInterval = 0.2f;
	constexpr int32 MaxWinnerPawnRetries = 15;   // 약 3초

	double GetServerNow(const UWorld* World)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
	}

	FTBEndingCue MakeCue(float Time, const TCHAR* Line, ETBEndingWinnerAction Action = ETBEndingWinnerAction::None)
	{
		FTBEndingCue Cue;
		Cue.Time = Time;
		Cue.Line = Line ? FText::FromString(Line) : FText::GetEmpty();
		Cue.WinnerAction = Action;
		return Cue;
	}
}

ATBLobbyEndingDirector::ATBLobbyEndingDirector()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

	// 재생 중에만 Tick (시간표 확인)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// 원점 표시용 루트 (에디터에서 위치·방향을 잡기 위함)
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("StageOrigin"));

	// 기본 시간표 (LS_LobbyEnding 기준). 에디터에서 시간·대사·몽타주 수정 가능
	Cues =
	{
		MakeCue(5.5f, TEXT("{Player}, 가장 많은 피를 모아오셨군요..")),
		MakeCue(9.0f, TEXT("잘했어요.")),
		MakeCue(11.5f, TEXT("그런데..당신의 피는 어떤 맛이 날까요?")),
		MakeCue(15.55f, nullptr, ETBEndingWinnerAction::Victim),          // NPCMontage에 흡혈 몽타주 지정
		MakeCue(18.3f, nullptr, ETBEndingWinnerAction::Collapse),
		MakeCue(20.0f, TEXT("당신의 피는 이런 맛이네요.. 다음엔 어떤 분이 찾아올지 기대되네요.")),
	};
}

void ATBLobbyEndingDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBLobbyEndingDirector, EndingState);
	DOREPLIFETIME(ATBLobbyEndingDirector, ReplicatedSequenceActor);
}

// [서버] 시작 조건 ----------------------

void ATBLobbyEndingDirector::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	// 전장에서 시간 종료로 넘어온 경우에만 엔딩 (처음 로비에 들어온 경우는 아무것도 안 함)
	const UTBMatchResultSubsystem* Results = GetGameInstance()->GetSubsystem<UTBMatchResultSubsystem>();
	if (!Results || !Results->HasPendingResult())
	{
		return;
	}

	if (!EndingSequence)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] EndingSequence가 비어 있어 엔딩을 건너뜀"));
		return;
	}

	// 전장이 ServerTravel URL에 붙여 보낸 인원
	if (const AGameModeBase* GameMode = GetWorld()->GetAuthGameMode())
	{
		ExpectedPlayers = UGameplayStatics::GetIntOption(GameMode->OptionsString, TEXT("ExpectedPlayers"), Results->GetPlayerCount());
	}

	UE_LOG(LogTemp, Log, TEXT("[LobbyEnding] 1등 %s / 인원 %d명 대기"), *Results->GetWinnerName(), ExpectedPlayers);

	// 클라들은 맵 이동 후 다시 접속하므로, 인원과 1등 폰이 준비될 때까지 주기적으로 확인
	GetWorldTimerManager().SetTimer(StartPollHandle, this, &ThisClass::TryBeginEnding, StartPollInterval, true, 0.0f);
	if (PlayerWaitTimeout > 0.0f)
	{
		GetWorldTimerManager().SetTimer(WaitTimeoutHandle, this, &ThisClass::HandleWaitTimeout, PlayerWaitTimeout, false);
	}
}

void ATBLobbyEndingDirector::HandleWaitTimeout()
{
	UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 대기 시간 초과: 접속한 인원으로 시작"));
	bForceStart = true;
	TryBeginEnding();
}

void ATBLobbyEndingDirector::TryBeginEnding()
{
	if (!HasAuthority() || EndingState.bActive)
	{
		return;
	}

	UTBMatchResultSubsystem* Results = GetGameInstance()->GetSubsystem<UTBMatchResultSubsystem>();
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!Results || !GameMode || !GameState)
	{
		return;
	}

	// Seamless Travel: 아직 맵을 로딩 중인 클라의 이전 PlayerController도 GetNumPlayers에 잡힘
	// → 인원만 보면 클라가 도착하기 전에 엔딩이 시작되므로, 맵 로딩을 끝낸 컨트롤러 수로 판단
	int32 NumPlayers = 0;
	int32 NumLoaded = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->PlayerState || PC->PlayerState->IsOnlyASpectator())
		{
			continue;
		}
		++NumPlayers;
		if (PC->HasClientLoadedCurrentWorld())
		{
			++NumLoaded;
		}
	}

	if ((NumPlayers < ExpectedPlayers || NumLoaded < NumPlayers) && !bForceStart)
	{
		return;
	}

	APlayerState* Winner = Results->FindWinner(GameState->PlayerArray);

	// 로딩 중인 1등은 전장에서 가져온 이전 PlayerState로 잡힘 (도착하면 새 PlayerState로 교체되고 이전 것은 파괴)
	// → 1등이 도착할 때까지 기다림 (대기 시간 초과로 강제 시작한 경우도 동일)
	if (Winner)
	{
		APlayerController* WinnerPC = Winner->GetPlayerController();
		if (!WinnerPC || !WinnerPC->HasClientLoadedCurrentWorld())
		{
			return;
		}
	}
	if (!Winner)
	{
		if (bForceStart)
		{
			// 1등이 로비로 돌아오지 않음 (접속 끊김 등) → 엔딩 생략
			UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 1등 %s 를 찾지 못해 엔딩 생략"), *Results->GetWinnerName());
			Results->Clear();
			GetWorldTimerManager().ClearTimer(StartPollHandle);
		}
		return;
	}

	// 폰이 아직 스폰되지 않았으면 다음 확인 때 다시
	ATBPlayer* Pawn = Winner->GetPawn<ATBPlayer>();
	if (!Pawn)
	{
		return;
	}

	// 로비는 직업을 복원하지 않아 1등도 기본 직업으로 스폰됨 → 전장 직업으로 한 번 다시 스폰
	const UTBCharacterClassData* WinnerClass = Results->GetWinnerClassData();
	ATBPlayerState* WinnerPS = Cast<ATBPlayerState>(Winner);
	if (!bWinnerClassRespawnRequested && WinnerClass && WinnerClass->PawnClass && WinnerPS
		&& !Pawn->IsA(WinnerClass->PawnClass.Get()))
	{
		bWinnerClassRespawnRequested = true;
		ATBGameModeBase* TBGameMode = Cast<ATBGameModeBase>(GameMode);
		APlayerController* PC = WinnerPS->GetPlayerController();
		if (TBGameMode && PC && WinnerPS->ApplyClassChange(WinnerClass))
		{
			TBGameMode->RespawnPlayerInPlace(PC);
			return;   // 다음 확인(StartPollInterval 뒤)에 새 폰으로 시작
		}
	}

	GetWorldTimerManager().ClearTimer(StartPollHandle);
	GetWorldTimerManager().ClearTimer(WaitTimeoutHandle);

	PlaceWinnerOnStage(*Pawn);

	EndingState.Winner = Winner;
	EndingState.StartServerTime = GetServerNow(GetWorld()) + StartDelay;
	EndingState.bActive = true;

	// 한 번 재생했으면 비움 → 다음에 로비로 돌아와도 반복되지 않음
	Results->Clear();

	// 시퀀스 끝의 검은 화면 동안 모두 PlayerStart에서 다시 시작
	const float RespawnTime = StartDelay + FMath::Max(0.0f, GetSequenceDurationSeconds() - RespawnLeadTime);
	GetWorldTimerManager().SetTimer(RespawnHandle, this, &ThisClass::RespawnAllPlayers, FMath::Max(0.01f, RespawnTime), false);

	UE_LOG(LogTemp, Log, TEXT("[LobbyEnding] 엔딩 시작: %s"), *Winner->GetPlayerName());

	// 재생을 소유할 시퀀스 액터를 먼저 만들어 복제 (시작 시각에 서버가 재생 → 모든 클라가 같은 위치로 동기화)
	CreateServerSequenceActor();
	GetWorldTimerManager().SetTimer(ServerPlayHandle, this, &ThisClass::ServerPlaySequence, FMath::Max(0.01f, StartDelay), false);

	// 서버(호스트)는 OnRep을 자동으로 받지 않음
	OnRep_EndingState();
	ForceNetUpdate();
}

// [서버] 재생 소유 시퀀스 액터 (Replicate Playback) ----------------------

void ATBLobbyEndingDirector::CreateServerSequenceActor()
{
	if (!HasAuthority() || !EndingSequence || IsValid(ReplicatedSequenceActor))
	{
		return;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bAutoPlay = false;
	Settings.bDisableMovementInput = true;
	Settings.bDisableLookAtInput = true;
	Settings.bHideHud = true;

	ALevelSequenceActor* OutActor = nullptr;
	ULevelSequencePlayer::CreateLevelSequencePlayer(this, EndingSequence, Settings, OutActor);
	if (!OutActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 서버 시퀀스 액터 생성 실패 (각 화면이 직접 재생)"));
		return;
	}

	// 서버 재생을 모든 클라이언트에 동기화 (SetReplicatePlayback이 액터 복제도 켬)
	OutActor->SetReplicatePlayback(true);
	OutActor->bAlwaysRelevant = true;
	ConfigureSequenceActorLocally(*OutActor);
	if (ULevelSequencePlayer* Player = OutActor->GetSequencePlayer())
	{
		Player->OnFinished.AddDynamic(this, &ThisClass::HandleServerSequenceFinished);
	}

	ReplicatedSequenceActor = OutActor;
	ForceNetUpdate();
}

void ATBLobbyEndingDirector::ServerPlaySequence()
{
	if (!HasAuthority() || !IsValid(ReplicatedSequenceActor))
	{
		return;
	}
	if (ULevelSequencePlayer* Player = ReplicatedSequenceActor->GetSequencePlayer())
	{
		Player->Play();
	}
}

void ATBLobbyEndingDirector::HandleServerSequenceFinished()
{
	// 클라이언트가 끝까지 재생할 여유를 두고 정리
	GetWorldTimerManager().SetTimer(ServerCleanupHandle, this, &ThisClass::DestroyServerSequenceActor, 2.0f, false);
}

void ATBLobbyEndingDirector::DestroyServerSequenceActor()
{
	if (!HasAuthority() || !IsValid(ReplicatedSequenceActor))
	{
		return;
	}
	if (ULevelSequencePlayer* Player = ReplicatedSequenceActor->GetSequencePlayer())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleServerSequenceFinished);
		Player->Stop();
	}
	ReplicatedSequenceActor->Destroy();
	ReplicatedSequenceActor = nullptr;
}

void ATBLobbyEndingDirector::ConfigureSequenceActorLocally(ALevelSequenceActor& InSequenceActor) const
{
	// 시퀀스 원점 = 이 액터 (수평 방향만). 카메라·LoreNPC 키가 이 위치 기준으로 재생됨
	InSequenceActor.bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(InSequenceActor.DefaultInstanceData))
	{
		InstanceData->TransformOrigin = FTransform(FRotator(0.0f, GetActorRotation().Yaw, 0.0f), GetActorLocation());
	}
	BindLoreNPC(InSequenceActor);
}

void ATBLobbyEndingDirector::PlaceWinnerOnStage(ATBPlayer& Pawn) const
{
	// 이 액터 위치 = 1등 발 위치. 캡슐 중심은 반 높이만큼 위
	const float HalfHeight = Pawn.GetCapsuleComponent() ? Pawn.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0f;
	const FRotator StageRotation(0.0f, GetActorRotation().Yaw, 0.0f);
	const FVector StageLocation = GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight);

	if (UCharacterMovementComponent* Movement = Pawn.GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}
	Pawn.SetActorLocationAndRotation(StageLocation, StageRotation, false, nullptr, ETeleportType::TeleportPhysics);

	// 컨트롤러 회전이 폰 회전을 다시 덮어쓰지 않도록 서버·소유 클라 모두 맞춤
	if (APlayerController* PC = Pawn.GetController<APlayerController>())
	{
		PC->SetControlRotation(StageRotation);
		PC->ClientSetRotation(StageRotation, true);
	}
}

// [각 클라] 재생 ----------------------

void ATBLobbyEndingDirector::OnRep_EndingState()
{
	ScheduleLocalPlayback();
}

void ATBLobbyEndingDirector::ScheduleLocalPlayback()
{
	if (!EndingState.bActive || bLocalPlaying || bLocalFinished || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 이미 끝났을 시간에 들어온 경우 (늦은 입장) 재생하지 않음
	const double Delay = EndingState.StartServerTime - GetServerNow(GetWorld());
	if (-Delay >= GetSequenceDurationSeconds())
	{
		bLocalFinished = true;
		return;
	}

	// 1등이 무대로 옮겨진 순간부터 HUD·프롬프트를 숨기고 입력을 막음 (시작 대기 시간 포함)
	EnterLocalCinematicMode();

	if (Delay > 0.0)
	{
		GetWorldTimerManager().SetTimer(LocalStartHandle, this, &ThisClass::StartLocalPlayback, static_cast<float>(Delay), false);
	}
	else
	{
		StartLocalPlayback();
	}
}

void ATBLobbyEndingDirector::StartLocalPlayback()
{
	if (bLocalPlaying || bLocalFinished || !EndingSequence)
	{
		return;
	}

	// 1등 폰·서버 시퀀스 액터가 이 클라에 아직 복제되지 않았으면 잠시 기다림 (못 받아도 3초 뒤엔 그냥 진행)
	ATBPlayer* Winner = EndingState.Winner ? EndingState.Winner->GetPawn<ATBPlayer>() : nullptr;
	if ((!Winner || !IsValid(ReplicatedSequenceActor)) && WinnerPawnRetryCount < MaxWinnerPawnRetries)
	{
		++WinnerPawnRetryCount;
		GetWorldTimerManager().SetTimer(LocalStartHandle, this, &ThisClass::StartLocalPlayback, WinnerPawnRetryInterval, false);
		return;
	}
	WinnerPawn = Winner;

	// 1등 발표 시점 방송 (오디오 등 연출 쪽이 구독)
	OnLocalPlaybackStarted.Broadcast();

	if (IsValid(ReplicatedSequenceActor))
	{
		// 서버가 재생하는 복제 시퀀스를 그대로 따라감 (재생 위치는 Replicate Playback이 동기화)
		SequenceActor = ReplicatedSequenceActor;
		SequencePlayer = SequenceActor->GetSequencePlayer();
		bUsingLocalFallback = false;
		if (!HasAuthority())
		{
			// 바인딩·원점은 복제되지 않으므로 이 화면에서 다시 설정 (서버는 생성할 때 설정함)
			ConfigureSequenceActorLocally(*SequenceActor);
		}
	}
	else
	{
		// 비상용: 복제 액터를 받지 못하면 예전처럼 이 화면에서 직접 만들어 재생
		FMovieSceneSequencePlaybackSettings Settings;
		Settings.bAutoPlay = false;
		Settings.bDisableMovementInput = true;
		Settings.bDisableLookAtInput = true;
		Settings.bHideHud = true;

		ALevelSequenceActor* OutActor = nullptr;
		SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(this, EndingSequence, Settings, OutActor);
		SequenceActor = OutActor;
		bUsingLocalFallback = true;
		if (SequenceActor)
		{
			ConfigureSequenceActorLocally(*SequenceActor);
		}
		UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 서버 시퀀스 액터를 받지 못해 이 화면에서 직접 재생"));
	}

	if (!SequencePlayer || !SequenceActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 시퀀스 플레이어 생성 실패"));
		bLocalFinished = true;
		ExitLocalCinematicMode();
		return;
	}
	SequencePlayer->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);

	// 1인칭이라 평소 숨긴 전신 메시를 1등 본인 화면에도 표시 (흡혈 컷신과 같은 함수)
	if (Winner && Winner->IsLocallyControlled())
	{
		Winner->SetDrainCutsceneView(true);
	}
	SetOtherPlayersHidden(true);

	// 자막 위젯은 첫 대사 때 생성 (미리 띄우면 WBP의 기본 글자가 보임) → EnsureDialogueWidget

	// LoreNPC가 1등 쪽으로 돌아보도록 원래 방향 저장 (끝나면 복구)
	if (LoreNPC && !bNPCRotationSaved)
	{
		NPCOriginalRotation = LoreNPC->GetActorRotation();
		bNPCRotationSaved = true;
	}

	// 시간 순서대로 실행하기 위해 정렬
	Cues.StableSort([](const FTBEndingCue& A, const FTBEndingCue& B) { return A.Time < B.Time; });
	NextCueIndex = 0;
	bLocalPlaying = true;
	SetActorTickEnabled(true);

	const double Elapsed = GetServerNow(GetWorld()) - EndingState.StartServerTime;
	if (bUsingLocalFallback)
	{
		SequencePlayer->Play();

		// 시작 시각보다 늦게 시작했으면 (복제·폰 대기) 그만큼 앞으로 이동해 모든 클라 화면을 맞춤
		if (Elapsed > 0.1)
		{
			const float JumpTo = static_cast<float>(SequencePlayer->GetStartTime().AsSeconds() + Elapsed);
			SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(JumpTo, EUpdatePositionMethod::Jump));
		}
	}
	else if (HasAuthority())
	{
		// 리슨 서버 호스트: 시작 타이머보다 먼저 들어왔어도 바로 재생 (이미 재생 중이면 무시됨)
		ServerPlaySequence();
	}

	// 클라이언트에서는 복제된 정지가 늦거나 OnFinished가 오지 않을 수 있어 길이만큼 지나면 직접 마무리
	const float Remaining = FMath::Max(0.1f, GetSequenceDurationSeconds() - static_cast<float>(FMath::Max(0.0, Elapsed)));
	GetWorldTimerManager().SetTimer(LocalFinishHandle, this, &ThisClass::HandleSequenceFinished, Remaining + 0.2f, false);
}

void ATBLobbyEndingDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bLocalPlaying || !SequencePlayer)
	{
		return;
	}

	// 시퀀스 카메라는 기본 초점 거리(1km)라 가까운 인물이 흐려짐 → 컷마다 초점 흐림 끄기
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (ACineCameraActor* CineCamera = Cast<ACineCameraActor>(PC->GetViewTarget()))
		{
			UCineCameraComponent* CameraComponent = CineCamera->GetCineCameraComponent();
			if (CameraComponent && CameraComponent->FocusSettings.FocusMethod != ECameraFocusMethod::Disable)
			{
				CameraComponent->FocusSettings.FocusMethod = ECameraFocusMethod::Disable;
			}
		}
	}

	// 시퀀스 현재 시간 기준으로 지나간 연출 실행
	const double SequenceTime = SequencePlayer->GetCurrentTime().AsSeconds() - SequencePlayer->GetStartTime().AsSeconds();
	while (Cues.IsValidIndex(NextCueIndex) && Cues[NextCueIndex].Time <= SequenceTime)
	{
		RunCue(Cues[NextCueIndex]);
		++NextCueIndex;
	}

	UpdateNPCTurn(DeltaSeconds, SequenceTime);
	UpdateDrainAlign(DeltaSeconds);
}

void ATBLobbyEndingDirector::StartDrainAlign()
{
	ATBPlayer* Winner = WinnerPawn.Get();
	if (!Winner || !LoreNPC)
	{
		return;
	}

	WinnerGroundLocation = Winner->GetActorLocation();
	DrainAlignState = EDrainAlignState::Attached;

	// 공중에 들어 올려도 떨어지지 않고, 네트워크 이동 보정이 끼어들지 않도록 이동 컴포넌트를 잠시 멈춤
	// (모든 머신이 같은 시간표로 같은 위치를 계산하므로 각자 로컬로 움직임)
	if (UCharacterMovementComponent* Movement = Winner->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->SetComponentTickEnabled(false);
		bWinnerMovementDisabled = true;
	}
}

void ATBLobbyEndingDirector::ReleaseDrainAlign()
{
	if (DrainAlignState == EDrainAlignState::Attached)
	{
		DrainAlignState = EDrainAlignState::Releasing;
	}
}

void ATBLobbyEndingDirector::UpdateDrainAlign(float DeltaSeconds)
{
	ATBPlayer* Winner = WinnerPawn.Get();
	if (DrainAlignState == EDrainAlignState::None || !Winner)
	{
		return;
	}

	const FVector Current = Winner->GetActorLocation();

	// 쓰러짐: 원래 바닥 위치로 천천히 내려옴
	if (DrainAlignState == EDrainAlignState::Releasing)
	{
		const FVector Next = FMath::VInterpTo(Current, WinnerGroundLocation, DeltaSeconds, DrainReleaseSpeed);
		Winner->SetActorLocation(Next, false, nullptr, ETeleportType::TeleportPhysics);
		if (FVector::DistSquared(Next, WinnerGroundLocation) < 1.0f)
		{
			DrainAlignState = EDrainAlignState::None;
		}
		return;
	}

	// 흡혈 중: LoreNPC 입 위치(애니에 따라 매 프레임 움직임)에 1등 목을 붙임
	const USkeletalMeshComponent* NPCMesh = LoreNPC ? LoreNPC->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	const USkeletalMeshComponent* WinnerMesh = Winner->GetMesh();
	if (!NPCMesh || !WinnerMesh || NPCMesh->GetBoneIndex(NPCHeadBone) == INDEX_NONE)
	{
		return;
	}

	FName NeckBone = NAME_None;
	for (const FName& Bone : WinnerNeckBones)
	{
		if (WinnerMesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			NeckBone = Bone;
			break;
		}
	}
	if (NeckBone.IsNone())
	{
		return;
	}

	// 입 위치 = 머리 본 + NPC 정면 기준 오프셋 (NPC 정면은 메시 Yaw + 보정값)
	const FRotator NPCFacing(0.0f, NPCMesh->GetComponentRotation().Yaw + GetNPCFacingYawOffset(), 0.0f);
	const FVector Mouth = NPCMesh->GetBoneLocation(NPCHeadBone) + NPCFacing.RotateVector(NPCMouthOffset);
	const FVector Neck = WinnerMesh->GetBoneLocation(NeckBone);

	// 목을 입으로 옮기는 만큼 액터를 이동. 바닥 아래로는 내려가지 않음 (들어 올리기만)
	FVector Target = Current + (Mouth - Neck);
	Target.Z = FMath::Max(Target.Z, WinnerGroundLocation.Z);
	Winner->SetActorLocation(FMath::VInterpTo(Current, Target, DeltaSeconds, DrainAlignSpeed), false, nullptr, ETeleportType::TeleportPhysics);
}

void ATBLobbyEndingDirector::RestoreWinnerMovement()
{
	DrainAlignState = EDrainAlignState::None;
	if (!bWinnerMovementDisabled)
	{
		return;
	}
	bWinnerMovementDisabled = false;
	if (ATBPlayer* Winner = WinnerPawn.Get())
	{
		if (UCharacterMovementComponent* Movement = Winner->GetCharacterMovement())
		{
			Movement->SetComponentTickEnabled(true);
		}
	}
}

void ATBLobbyEndingDirector::UpdateNPCTurn(float DeltaSeconds, double SequenceTime)
{
	if (!LoreNPC || SequenceTime < NPCTurnStartTime)
	{
		return;
	}

	const USkeletalMeshComponent* NPCMesh = LoreNPC->FindComponentByClass<USkeletalMeshComponent>();
	const ATBPlayer* Winner = WinnerPawn.Get();
	const FVector Target = Winner ? Winner->GetActorLocation() : GetActorLocation();
	const FVector ToTarget = (Target - LoreNPC->GetActorLocation()).GetSafeNormal2D();
	if (!NPCMesh || ToTarget.IsNearlyZero())
	{
		return;
	}

	// 메시가 지금 바라보는 방향과 1등 방향의 차이만큼 액터를 회전 (메시 정면 축은 NPCMeshForwardYawOffset로 보정)
	const float MeshFacingYaw = NPCMesh->GetComponentRotation().Yaw + GetNPCFacingYawOffset();
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(MeshFacingYaw, ToTarget.Rotation().Yaw);
	const float Step = FMath::Clamp(DeltaYaw, -NPCTurnSpeed * DeltaSeconds, NPCTurnSpeed * DeltaSeconds);
	if (!FMath::IsNearlyZero(Step, 0.01f))
	{
		LoreNPC->AddActorWorldRotation(FRotator(0.0f, Step, 0.0f));
	}
}

void ATBLobbyEndingDirector::EnsureDialogueWidget()
{
	if (DialogueWidget || !DialogueWidgetClass)
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->IsLocalController())
	{
		DialogueWidget = CreateWidget<UTBDialogueWidget>(PC, DialogueWidgetClass);
		if (DialogueWidget)
		{
			DialogueWidget->AddToViewport(30);
		}
	}
}

void ATBLobbyEndingDirector::RespawnAllPlayers()
{
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (!HasAuthority() || !GameMode)
	{
		return;
	}

	// 먼저 기존 폰을 모두 없앤 뒤 스폰해야 PlayerStart 점유 검사가 새 폰끼리만 비교됨
	TArray<APlayerController*> Controllers;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}
		Controllers.Add(PC);
		if (APawn* Pawn = PC->GetPawn())
		{
			PC->UnPossess();
			Pawn->Destroy();
		}
	}

	// 엔딩용으로 넣었던 1등 직업을 비움 → 모두 기본 직업으로 다시 시작하고 로비에서 새로 고름
	if (ATBPlayerState* WinnerPS = Cast<ATBPlayerState>(EndingState.Winner))
	{
		WinnerPS->ClearSelectedClassData();
	}

	// 직업은 PlayerState에 남아 있으므로 같은 캐릭터로 PlayerStart에서 다시 시작
	for (APlayerController* PC : Controllers)
	{
		GameMode->RestartPlayer(PC);
	}
	UE_LOG(LogTemp, Log, TEXT("[LobbyEnding] 엔딩 종료: %d명 PlayerStart에서 재시작"), Controllers.Num());
}

void ATBLobbyEndingDirector::RunCue(const FTBEndingCue& Cue)
{
	if (!Cue.Line.IsEmpty())
	{
		EnsureDialogueWidget();
		if (DialogueWidget)
		{
			DialogueWidget->ShowCinematicLine(FormatLine(Cue.Line), Cue.Voice);
		}
	}

	// LoreNPC 메시는 애님 블루프린트 없이 대기 애니 하나만 재생하는 단일 애니 모드라 몽타주가 동작하지 않음
	// → 애니메이션을 직접 재생하고 끝나면 원래 대기 애니로 복귀
	if (Cue.NPCMontage && LoreNPC)
	{
		// 흡혈 애니는 대기 자세와 정면이 반대라 재생하는 동안 액터를 돌려 같은 방향을 보게 함 (끝나면 RestoreCinematicAnim에서 복귀)
		SetNPCCueAnimRotated(true);
		PlayCinematicAnim(LoreNPC->FindComponentByClass<USkeletalMeshComponent>(), Cue.NPCMontage, true);
	}

	PlayWinnerAction(Cue.WinnerAction);

	// 물어뜯는 순간 1등 목에서 피가 터지도록 목 본에 붙여 재생 (각 화면에서 로컬로)
	if (!Cue.WinnerBloodEffects.IsEmpty())
	{
		ATBPlayer* Winner = WinnerPawn.Get();
		USkeletalMeshComponent* WinnerMesh = Winner ? Winner->GetMesh() : nullptr;
		if (WinnerMesh)
		{
			const FName Bone = WinnerMesh->GetBoneIndex(WinnerBloodBone) != INDEX_NONE ? WinnerBloodBone : NAME_None;
			for (UNiagaraSystem* Effect : Cue.WinnerBloodEffects)
			{
				if (Effect)
				{
					UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, WinnerMesh, Bone, FVector::ZeroVector, FRotator::ZeroRotator,
						EAttachLocation::SnapToTarget, true);
				}
			}
		}
	}
}

void ATBLobbyEndingDirector::PlayCinematicAnim(USkeletalMeshComponent* Mesh, const UAnimMontage* Montage, bool bRestoreWhenDone)
{
	if (!Mesh || !Montage || Montage->SlotAnimTracks.IsEmpty() || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
	{
		return;
	}

	// 몽타주 안의 원본 애니메이션 (리타깃한 AS_ 시퀀스)
	UAnimSequenceBase* Anim = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference();
	if (!Anim)
	{
		return;
	}

	// 처음 바꾸는 메시만 원래 상태 저장 (흡혈 → 쓰러짐처럼 연달아 바꿔도 처음 상태로 복구)
	FCinematicAnimRestore* Restore = CinematicAnimRestores.FindByPredicate(
		[Mesh](const FCinematicAnimRestore& Entry) { return Entry.Mesh.Get() == Mesh; });
	if (!Restore)
	{
		Restore = &CinematicAnimRestores.AddDefaulted_GetRef();
		Restore->Mesh = Mesh;
		Restore->bWasAnimBlueprint = Mesh->GetAnimationMode() == EAnimationMode::AnimationBlueprint;
		Restore->PreviousAnim = Mesh->AnimationData.AnimToPlay;
		Restore->bPreviousLooping = Mesh->AnimationData.bSavedLooping;
	}

	// 리슨 서버에서 클라가 조종하는 폰(1등이 클라일 때)은 엔진이 bOnlyAllowAutonomousTickPose를 켜 둠
	// → 클라 이동 패킷이 올 때만 포즈가 진행돼, 입력이 막힌 컷신 중에는 직전 자세(idle)로 멈춤
	// 컷신 동안은 메시가 스스로 애니를 진행하게 하고, 복구 시 원래 규칙으로 되돌림 (RestoreCinematicAnim)
	Mesh->bOnlyAllowAutonomousTickPose = false;

	// 단일 애니 모드: ABP(로코모션·팔 조준 레이어)를 거치지 않고 이 애니만 재생. 반복 안 함 → 끝 프레임에서 멈춤(쓰러진 자세 유지)
	Mesh->PlayAnimation(Anim, false);

	GetWorldTimerManager().ClearTimer(Restore->RestoreTimer);
	if (bRestoreWhenDone)
	{
		TWeakObjectPtr<USkeletalMeshComponent> WeakMesh(Mesh);
		GetWorldTimerManager().SetTimer(Restore->RestoreTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakMesh]()
		{
			RestoreCinematicAnim(WeakMesh.Get());
		}), FMath::Max(0.05f, Anim->GetPlayLength()), false);
	}
}

void ATBLobbyEndingDirector::RestoreCinematicAnim(USkeletalMeshComponent* Mesh)
{
	const int32 Index = CinematicAnimRestores.IndexOfByPredicate(
		[Mesh](const FCinematicAnimRestore& Entry) { return Entry.Mesh.Get() == Mesh; });
	if (Index == INDEX_NONE)
	{
		return;
	}

	FCinematicAnimRestore& Restore = CinematicAnimRestores[Index];
	GetWorldTimerManager().ClearTimer(Restore.RestoreTimer);
	if (Mesh)
	{
		if (Restore.bWasAnimBlueprint)
		{
			// 애님 블루프린트 모드로 되돌리면 ABP가 새로 초기화됨 (팔·무기 레이어 복구)
			Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		}
		else if (UAnimationAsset* Previous = Restore.PreviousAnim.Get())
		{
			Mesh->PlayAnimation(Previous, Restore.bPreviousLooping);
		}

		// PlayCinematicAnim에서 끈 자동 포즈 제한을 엔진 규칙대로 다시 계산 (원격 조종 폰이면 다시 켜짐)
		if (ACharacter* Character = Cast<ACharacter>(Mesh->GetOwner()); Character && Character->GetMesh() == Mesh)
		{
			Character->UpdateMeshAllowAutonomousTickPose();
		}

		// LoreNPC가 대기 애니로 돌아오면 돌려 두었던 회전도 되돌림
		if (LoreNPC && Mesh->GetOwner() == LoreNPC)
		{
			SetNPCCueAnimRotated(false);
		}
	}
	CinematicAnimRestores.RemoveAtSwap(Index);
}

void ATBLobbyEndingDirector::SetNPCCueAnimRotated(bool bRotated)
{
	if (!LoreNPC || bNPCCueAnimRotated == bRotated || FMath::IsNearlyZero(NPCCueAnimYawOffset))
	{
		return;
	}
	bNPCCueAnimRotated = bRotated;
	LoreNPC->AddActorWorldRotation(FRotator(0.0f, bRotated ? NPCCueAnimYawOffset : -NPCCueAnimYawOffset, 0.0f));
}

void ATBLobbyEndingDirector::RestoreCinematicAnims()
{
	while (!CinematicAnimRestores.IsEmpty())
	{
		USkeletalMeshComponent* Mesh = CinematicAnimRestores.Last().Mesh.Get();
		if (Mesh)
		{
			RestoreCinematicAnim(Mesh);
		}
		else
		{
			GetWorldTimerManager().ClearTimer(CinematicAnimRestores.Last().RestoreTimer);
			CinematicAnimRestores.Pop();
		}
	}
}

void ATBLobbyEndingDirector::EnterLocalCinematicMode()
{
	if (bLocalCinematicMode)
	{
		return;
	}
	bLocalCinematicMode = true;

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (ATBPlayerHUD* HUD = PC ? PC->GetHUD<ATBPlayerHUD>() : nullptr)
	{
		HUD->SetCinematicMode(true);
	}
	// 상호작용(대화하기) 등 폰 입력 차단. 이동·시점은 시퀀스 설정에서도 막음
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		Pawn->DisableInput(PC);
	}
}

void ATBLobbyEndingDirector::ExitLocalCinematicMode()
{
	if (!bLocalCinematicMode)
	{
		return;
	}
	bLocalCinematicMode = false;

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		Pawn->EnableInput(PC);
	}
	// HUD 복구 시 매치 후 복귀라면 직업 선택 창이 열림
	if (ATBPlayerHUD* HUD = PC ? PC->GetHUD<ATBPlayerHUD>() : nullptr)
	{
		HUD->SetCinematicMode(false);
	}
}

void ATBLobbyEndingDirector::PlayWinnerAction(ETBEndingWinnerAction Action)
{
	ATBPlayer* Winner = WinnerPawn.Get();
	if (Action == ETBEndingWinnerAction::None || !Winner)
	{
		return;
	}

	const FTBEndingWinnerMontages& Montages = FindWinnerMontages(*Winner);
	const UAnimMontage* Montage = Action == ETBEndingWinnerAction::Victim ? Montages.VictimMontage.Get() : Montages.CollapseMontage.Get();

	// ABP의 몽타주 슬롯 뒤에 총 쥔 팔 레이어가 덮여서, ABP를 잠시 끄고 애니메이션만 재생
	// 쓰러짐은 끝 프레임에서 멈춘 채 유지되고, 컷신이 끝날 때 ABP로 복구 (StopLocalPlayback)
	PlayCinematicAnim(Winner->GetMesh(), Montage, false);

	// 흡혈당하는 동안 목을 LoreNPC 입에 붙이고, 쓰러질 때 놓아줌
	if (Action == ETBEndingWinnerAction::Victim)
	{
		StartDrainAlign();
	}
	else if (Action == ETBEndingWinnerAction::Collapse)
	{
		ReleaseDrainAlign();
	}
}

const FTBEndingWinnerMontages& ATBLobbyEndingDirector::FindWinnerMontages(const ATBPlayer& Winner) const
{
	// BP_Crow → ATBPlayer 순으로 부모를 따라가며 가장 가까운 설정 사용
	for (UClass* Class = Winner.GetClass(); Class && Class->IsChildOf<ATBPlayer>(); Class = Class->GetSuperClass())
	{
		if (const FTBEndingWinnerMontages* Found = WinnerMontagesByClass.Find(TSubclassOf<ATBPlayer>(Class)))
		{
			return *Found;
		}
	}
	return DefaultWinnerMontages;
}

void ATBLobbyEndingDirector::BindLoreNPC(ALevelSequenceActor& InSequenceActor) const
{
	if (!LoreNPC || !EndingSequence || !EndingSequence->GetMovieScene())
	{
		return;
	}

	// 시퀀스의 "LoreNPC" 바인딩을 이 레벨의 LoreNPC로 덮어씀
	UMovieScene* MovieScene = EndingSequence->GetMovieScene();
	for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
	{
		const FMovieScenePossessable& Possessable = MovieScene->GetPossessable(Index);
		if (Possessable.GetName() == LoreNPCBindingName)
		{
			InSequenceActor.SetBinding(UE::MovieScene::FRelativeObjectBindingID(Possessable.GetGuid()), { LoreNPC.Get() });
			return;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[LobbyEnding] 시퀀스에 '%s' 바인딩이 없음"), *LoreNPCBindingName);
}

void ATBLobbyEndingDirector::SetOtherPlayersHidden(bool bHide)
{
	// 1등 외 플레이어는 컷신 화면에 걸리지 않게 숨김
	if (bHide)
	{
		for (TActorIterator<ATBPlayer> It(GetWorld()); It; ++It)
		{
			if (*It != WinnerPawn.Get() && !It->IsHidden())
			{
				It->SetActorHiddenInGame(true);
				HiddenPlayers.Add(*It);
			}
		}
		return;
	}

	for (const TWeakObjectPtr<AActor>& Player : HiddenPlayers)
	{
		if (AActor* Actor = Player.Get())
		{
			Actor->SetActorHiddenInGame(false);
		}
	}
	HiddenPlayers.Reset();
}

FText ATBLobbyEndingDirector::FormatLine(const FText& Line) const
{
	const FString WinnerName = EndingState.Winner ? EndingState.Winner->GetPlayerName() : FString();
	FFormatNamedArguments Args;
	Args.Add(TEXT("Player"), FText::FromString(WinnerName));
	return FText::Format(FTextFormat(Line), Args);
}

float ATBLobbyEndingDirector::GetSequenceDurationSeconds() const
{
	const UMovieScene* MovieScene = EndingSequence ? EndingSequence->GetMovieScene() : nullptr;
	if (!MovieScene)
	{
		return 0.0f;
	}
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	const int32 Frames = Range.GetUpperBoundValue().Value - Range.GetLowerBoundValue().Value;
	return static_cast<float>(MovieScene->GetTickResolution().AsSeconds(FFrameTime(Frames)));
}

void ATBLobbyEndingDirector::HandleSequenceFinished()
{
	StopLocalPlayback();
}

void ATBLobbyEndingDirector::StopLocalPlayback()
{
	if (!bLocalPlaying)
	{
		return;
	}
	bLocalPlaying = false;
	bLocalFinished = true;
	SetActorTickEnabled(false);

	GetWorldTimerManager().ClearTimer(LocalStartHandle);

	if (DialogueWidget)
	{
		DialogueWidget->CloseDialogue();
		DialogueWidget = nullptr;
	}

	// 1등·LoreNPC 애니메이션을 원래 ABP / 대기 애니로 복구
	RestoreCinematicAnims();
	RestoreWinnerMovement();
	if (ATBPlayer* Winner = WinnerPawn.Get())
	{
		if (Winner->IsLocallyControlled())
		{
			Winner->SetDrainCutsceneView(false);
		}
	}
	SetOtherPlayersHidden(false);

	// LoreNPC를 원래 바라보던 방향으로 (화면이 검은 동안)
	if (LoreNPC && bNPCRotationSaved)
	{
		LoreNPC->SetActorRotation(NPCOriginalRotation);
		bNPCRotationSaved = false;
	}
	bNPCCueAnimRotated = false;

	GetWorldTimerManager().ClearTimer(LocalFinishHandle);

	// Stop 시 카메라·이동/시점 입력이 원래대로 복구
	// 복제 시퀀스는 서버가 정지·정리하므로, 이 화면에서 직접 만든 비상용 시퀀스만 여기서 정지·삭제
	if (IsValid(SequencePlayer))
	{
		SequencePlayer->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		if (bUsingLocalFallback)
		{
			SequencePlayer->Stop();
		}
	}
	if (bUsingLocalFallback && IsValid(SequenceActor))
	{
		SequenceActor->Destroy();
	}
	SequencePlayer = nullptr;
	SequenceActor = nullptr;
	bUsingLocalFallback = false;
	WinnerPawn.Reset();

	// 시퀀스의 페이드 아웃(검은 화면)에서 이어서 밝아짐. 그 사이 서버가 PlayerStart에서 다시 스폰
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager && FadeInAfterEnding > 0.0f)
		{
			PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FadeInAfterEnding, FLinearColor::Black, false, false);
		}
	}

	// 마지막에 HUD 복구 → 매치 후 복귀면 여기서 직업 선택 창이 열리며 UI 입력 모드를 잡음
	ExitLocalCinematicMode();
}

void ATBLobbyEndingDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLocalPlayback();
	RestoreCinematicAnims();
	ExitLocalCinematicMode();
	GetWorldTimerManager().ClearTimer(StartPollHandle);
	GetWorldTimerManager().ClearTimer(WaitTimeoutHandle);
	GetWorldTimerManager().ClearTimer(LocalStartHandle);
	GetWorldTimerManager().ClearTimer(RespawnHandle);
	GetWorldTimerManager().ClearTimer(ServerPlayHandle);
	GetWorldTimerManager().ClearTimer(ServerCleanupHandle);
	DestroyServerSequenceActor();
	Super::EndPlay(EndPlayReason);
}
