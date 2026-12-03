#include "Framework/TBLobbyManager.h"

#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/GameInstance.h"
#include "Framework/TBClassSelectionSubsystem.h"
#include "Framework/TBGameModeBase.h"
#include "Framework/TBLobbyStartCutscene.h"
#include "Framework/TBStartBoomCameraShake.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "NPC/TBReadyNPC.h"
#include "NPC/TBStartGameNPC.h"
#include "TimerManager.h"
#include "UI/TBPlayerHUD.h"
#include "UObject/ConstructorHelpers.h"

ATBLobbyManager::ATBLobbyManager()
{
	bReplicates = true;
	// 거리와 상관없이 모든 클라이언트에 복제
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;

	// 시작 컷신 기본값 (레벨 인스턴스에서 바꿀 수 있음)
	static ConstructorHelpers::FObjectFinder<UAnimMontage> RecallMontage(
		TEXT("/Game/_Assets/_Modified/NPC/Recall_Montage.Recall_Montage"));
	if (RecallMontage.Succeeded())
	{
		StartCutsceneMontage = RecallMontage.Object;
	}
	BoomCameraShake = UTBStartBoomCameraShake::StaticClass();

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultBoomSound(
		TEXT("/Game/_Game/Audio/SFX/Monster/soundreality-explosion-fx-343683.soundreality-explosion-fx-343683"));
	if (DefaultBoomSound.Succeeded())
	{
		BoomSound = DefaultBoomSound.Object;
	}
}

void ATBLobbyManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBLobbyManager, Entries);
}

void ATBLobbyManager::BeginPlay()
{
	Super::BeginPlay();

	// 목록 관리는 서버만
	if (!HasAuthority())
	{
		return;
	}

	// 호스트는 이 BeginPlay보다 먼저 로그인함 (LoadMap: SpawnPlayActor → BeginPlay 순서)
	// → 이벤트를 놓친 플레이어를 PlayerArray로 먼저 채움
	if (const AGameStateBase* GameState = GetWorld()->GetGameState())
	{
		for (APlayerState* PlayerState : GameState->PlayerArray)
		{
			AddEntry(PlayerState);
		}
	}

	// 이후 입장/퇴장은 엔진 전역 이벤트로 받음
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ThisClass::HandlePostLogin);
	SeamlessTravelHandle = ATBGameModeBase::SeamlessTravelPlayerEvent.AddUObject(this, &ThisClass::HandlePostLogin);
	LogoutHandle = FGameModeEvents::GameModeLogoutEvent.AddUObject(this, &ThisClass::HandleLogout);

	NotifyChanged();
}

void ATBLobbyManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 전역(static) 이벤트라서 해제하지 않으면 파괴된 뒤에도 호출될 수 있음
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	ATBGameModeBase::SeamlessTravelPlayerEvent.Remove(SeamlessTravelHandle);
	FGameModeEvents::GameModeLogoutEvent.Remove(LogoutHandle);

	Super::EndPlay(EndPlayReason);
}

// 입장 / 퇴장 ----------------------

void ATBLobbyManager::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// 같은 프로세스의 다른 월드(PIE 단일 프로세스) 이벤트는 무시
	if (!GameMode || GameMode->GetWorld() != GetWorld() || !NewPlayer)
	{
		return;
	}

	// Seamless Travel로 돌아오면 BeginPlay 때 PlayerArray에 있던 이전 PlayerState가
	// 도착 시점에 새 PlayerState로 교체·파괴됨 (Logout 없음) → 파괴된 항목을 먼저 정리
	Entries.RemoveAll([](const FTBLobbyReadyEntry& Entry)
	{
		return !IsValid(Entry.PlayerState);
	});

	// 이 시점에 PlayerState는 있지만 Pawn은 아직 없음 (로비는 PlayerState만 사용)
	AddEntry(NewPlayer->GetPlayerState<APlayerState>());
	NotifyChanged();
}

void ATBLobbyManager::HandleLogout(AGameModeBase* GameMode, AController* Exiting)
{
	if (!GameMode || GameMode->GetWorld() != GetWorld() || !Exiting)
	{
		return;
	}

	RemoveEntry(Exiting->GetPlayerState<APlayerState>());
	NotifyChanged();
}

// 목록 조작 ----------------------

void ATBLobbyManager::AddEntry(APlayerState* PlayerState)
{
	// BeginPlay 초기화와 PostLogin이 겹쳐도 한 번만 추가
	if (!IsValid(PlayerState) || FindEntry(PlayerState))
	{
		return;
	}

	FTBLobbyReadyEntry& NewEntry = Entries.AddDefaulted_GetRef();
	NewEntry.PlayerState = PlayerState;
	NewEntry.bReady = false;
	NewEntry.ClassData = nullptr;
}

void ATBLobbyManager::RemoveEntry(APlayerState* PlayerState)
{
	if (!PlayerState)
	{
		return;
	}

	Entries.RemoveAll([PlayerState](const FTBLobbyReadyEntry& Entry)
	{
		return Entry.PlayerState == PlayerState;
	});
}

FTBLobbyReadyEntry* ATBLobbyManager::FindEntry(const APlayerState* PlayerState)
{
	return Entries.FindByPredicate([PlayerState](const FTBLobbyReadyEntry& Entry)
	{
		return Entry.PlayerState == PlayerState;
	});
}

// 준비 / 시작 ----------------------

void ATBLobbyManager::ToggleReady(APlayerState* PlayerState)
{
	// 맵 이동이 시작된 뒤에는 상태를 바꾸지 않음
	if (!HasAuthority() || bTravelStarted)
	{
		return;
	}

	FTBLobbyReadyEntry* Entry = FindEntry(PlayerState);
	if (!Entry)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBLobby] ToggleReady: 목록에 없는 플레이어 %s"), *GetNameSafe(PlayerState));
		return;
	}

	// 직업을 고르기 전에는 준비완료 불가 (준비 취소는 허용)
	if (!Entry->bReady && !Entry->ClassData)
	{
		UE_LOG(LogTemp, Log, TEXT("[TBLobby] %s: 직업 미선택이라 준비 불가"), *PlayerState->GetPlayerName());
		return;
	}
	
	Entry->bReady = !Entry->bReady;
	UE_LOG(LogTemp, Log, TEXT("[TBLobby] %s → %s"),
		*PlayerState->GetPlayerName(), Entry->bReady ? TEXT("Ready") : TEXT("Not Ready"));

	NotifyChanged();
}

int32 ATBLobbyManager::GetReadyCount() const
{
	int32 Count = 0;
	for (const FTBLobbyReadyEntry& Entry : Entries)
	{
		if (Entry.bReady)
		{
			++Count;
		}
	}
	return Count;
}

bool ATBLobbyManager::IsPlayerReady(const APlayerState* PlayerState) const
{
	// FindEntry는 수정용(non-const)이라 조회 전용으로 따로 찾음
	const FTBLobbyReadyEntry* Entry = Entries.FindByPredicate([PlayerState](const FTBLobbyReadyEntry& Candidate)
	{
		return Candidate.PlayerState == PlayerState;
	});
	return Entry && Entry->bReady;
}

bool ATBLobbyManager::CanStartGame() const
{
	// 최소 인원 충족 + 전원 준비 (호스트 포함)
	return Entries.Num() >= MinPlayersToStart
		&& GetReadyCount() == Entries.Num();
}

void ATBLobbyManager::StartGame()
{
	// 서버만 / 한 번만 / 조건 재검사 (NPC 쪽 검사를 믿지 않고 여기서도 확인)
	if (!HasAuthority() || bTravelStarted || !CanStartGame())
	{
		return;
	}

	bTravelStarted = true;

	// 고른 직업을 GameInstance에 보관 → 전장 GameMode가 로그인 시 복원
	if (UTBClassSelectionSubsystem* Selection = GetGameInstance()->GetSubsystem<UTBClassSelectionSubsystem>())
	{
		Selection->Clear();
		for (const FTBLobbyReadyEntry& Entry : Entries)
		{
			Selection->SaveSelection(Entry.PlayerState, Entry.ClassData);
		}
	}

	// 시작 컷신을 모두에게 재생하고, 끝나는 시점(쾅 → 검은 화면)에 이동
	Multicast_PlayStartCutscene();

	// 쾅 이후: 문 연출이 있으면 그 길이, 없으면 짧은 페이드
	const float AfterBoomTime = (ExitCutscene && StartCutsceneCamera)
		? ExitCutscene->GetDuration()
		: FadeOutDelay + FadeOutTime;
	const float TravelDelay = GetBoomTime() + AfterBoomTime + 0.1f;
	UE_LOG(LogTemp, Log, TEXT("[TBLobby] 시작 컷신 재생, %.2f초 뒤 이동"), TravelDelay);
	GetWorldTimerManager().SetTimer(StartCutsceneTravelTimer, this, &ThisClass::TravelToBattlefield, TravelDelay, false);
}

void ATBLobbyManager::TravelToBattlefield()
{
	// 넘어갈 인원을 같이 전달 → Battlefield의 LevelManager가 이 인원의 로딩 완료를 기다림
	// (컷신 중 나간 사람은 Logout에서 목록에서 빠지므로 지금 인원으로 계산)
	const FString TravelURL = FString::Printf(TEXT("%s?listen?ExpectedPlayers=%d"),
		*BattlefieldMapPath, Entries.Num());

	UE_LOG(LogTemp, Log, TEXT("[TBLobby] ServerTravel: %s"), *TravelURL);
	GetWorld()->ServerTravel(TravelURL);
}

// 시작 컷신 ----------------------

float ATBLobbyManager::GetBoomTime() const
{
	float MontageLength = 0.0f;
	if (StartCutsceneMontage)
	{
		MontageLength = StartCutsceneMontage->GetPlayLength() / FMath::Max(StartCutsceneMontage->RateScale, KINDA_SMALL_NUMBER);
	}
	return FMath::Max(0.0f, MontageLength + BoomTimeOffset);
}

void ATBLobbyManager::Multicast_PlayStartCutscene_Implementation()
{
	// 1) 이 머신의 플레이어: HUD 숨김, 입력 차단, 컷신 카메라로 전환
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->IsLocalController())
	{
		if (ATBPlayerHUD* HUD = PC->GetHUD<ATBPlayerHUD>())
		{
			HUD->SetCinematicMode(true);
		}
		if (APawn* Pawn = PC->GetPawn())
		{
			Pawn->DisableInput(PC);
		}
		if (StartCutsceneCamera)
		{
			PC->SetViewTargetWithBlend(StartCutsceneCamera, CameraBlendTime, VTBlend_Cubic);
		}
	}

	// 2) 모든 NPC 이름표 숨김 (맵 이동으로 끝나므로 다시 켜지 않음)
	//    준비 NPC + 시작 NPC는 같은 몽타주 재생 (LoreNPC 등 다른 NPC는 제외)
	for (TActorIterator<ATBNPCBase> It(GetWorld()); It; ++It)
	{
		It->SetNameplateVisible(false);

		if (It->IsA<ATBReadyNPC>() || It->IsA<ATBStartGameNPC>())
		{
			It->PlayCinematicMontage(StartCutsceneMontage);
		}
	}

	// 3) 몽타주가 끝날 즈음 쾅 (서버의 이동 타이머도 같은 GetBoomTime 기준)
	const float BoomTime = GetBoomTime();
	if (BoomTime > 0.0f)
	{
		GetWorldTimerManager().SetTimer(StartCutsceneBoomTimer, this, &ThisClass::PlayLocalBoom, BoomTime, false);
	}
	else
	{
		PlayLocalBoom();
	}
}

void ATBLobbyManager::PlayLocalBoom()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APlayerCameraManager* CameraManager = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (CameraManager)
	{
		if (BoomCameraShake)
		{
			CameraManager->StartCameraShake(BoomCameraShake, BoomShakeScale);
		}
		// 하얗게 번쩍 → 빠르게 원래 화면으로
		if (BoomFlashTime > 0.0f)
		{
			CameraManager->StartCameraFade(1.0f, 0.0f, BoomFlashTime, FLinearColor::White);
		}
	}

	if (BoomSound)
	{
		UGameplayStatics::PlaySound2D(this, BoomSound);
	}

	// 쾅 이후 연출: 문 쪽으로 돌아서 나감 (끝에 검은 화면까지 담당)
	if (ExitCutscene && StartCutsceneCamera)
	{
		ExitCutscene->PlayLocal(StartCutsceneCamera);
		return;
	}

	GetWorldTimerManager().SetTimer(StartCutsceneFadeTimer, this, &ThisClass::PlayLocalFadeOut,
		FMath::Max(FadeOutDelay, KINDA_SMALL_NUMBER), false);
}

void ATBLobbyManager::PlayLocalFadeOut()
{
	// 검은 화면을 유지한 채 이동 → 로딩 화면으로 이어짐
	// 오디오 페이드는 끔: Seamless Travel은 카메라 매니저를 전장으로 가져가므로,
	// 유지 중인 오디오 페이드가 클라이언트에서 전장 볼륨을 매 프레임 0으로 덮어씀
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (APlayerCameraManager* CameraManager = PC ? PC->PlayerCameraManager.Get() : nullptr)
	{
		CameraManager->StartCameraFade(0.0f, 1.0f, FadeOutTime, FLinearColor::Black, /*bShouldFadeAudio=*/false, /*bHoldWhenFinished=*/true);
	}
}

// 알림 ----------------------

void ATBLobbyManager::NotifyChanged()
{
	// 서버(호스트)는 OnRep을 받지 않으므로 직접 호출
	OnRep_Entries();
	// 다음 복제 주기를 기다리지 않고 바로 보냄
	ForceNetUpdate();
}

void ATBLobbyManager::OnRep_Entries()
{
	OnLobbyChangedEvent.Broadcast();
}

// 직업 변경 ----------------------

ETBClassChangeResult ATBLobbyManager::ApproveClassChange(APlayerState* PlayerState, const UTBCharacterClassData* NewClassData)
{
	if (!HasAuthority() || bTravelStarted)
	{
		return ETBClassChangeResult::TravelStarted;
	}

	// 클라가 보낸 값은 목록에 있는 것만 허용
	const bool bAllowed = NewClassData && AvailableClasses.ContainsByPredicate(
		[NewClassData](const TObjectPtr<UTBCharacterClassData>& Data) { return Data.Get() == NewClassData; });
	if (!bAllowed)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBLobby] 허용되지 않은 직업 요청: %s"), *GetNameSafe(NewClassData));
		return ETBClassChangeResult::NotAllowed;
	}

	FTBLobbyReadyEntry* Entry = FindEntry(PlayerState);
	if (!Entry)
	{
		return ETBClassChangeResult::NotInLobby;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - Entry->LastClassChangeTime < ClassChangeCooldown)
	{
		return ETBClassChangeResult::Cooldown;
	}

	// 장부 기록: 준비 해제를 폰 교체보다 먼저 → 교체 도중 게임 시작 방지
	Entry->ClassData = NewClassData;
	Entry->bReady = false;
	Entry->LastClassChangeTime = Now;
	NotifyChanged();

	UE_LOG(LogTemp, Log, TEXT("[TBLobby] %s → %s 승인"),
		*PlayerState->GetPlayerName(), *NewClassData->DisplayName.ToString());
	return ETBClassChangeResult::Approved;
}
