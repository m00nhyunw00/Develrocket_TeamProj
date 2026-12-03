#include "Audio/TBAudioSubsystem.h"

#include "Audio/TBAudioSettings.h"
#include "Audio/TBAnnouncementSet.h"
#include "AudioDevice.h"
#include "AudioModulationStatics.h"
#include "Components/AudioComponent.h"
#include "Components/DaySystemComponent.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBLobbyEndingDirector.h"
#include "Framework/TBLobbyManager.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "SoundControlBus.h"
#include "SoundControlBusMix.h"

bool UTBAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	// 에디터 프리뷰·썸네일 월드 제외, 실제 게임 월드에만 생성
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}

	// 생성 시점에 월드 NetMode가 미확정일 수 있어 전역 값으로 전용 서버 판별
	return !IsRunningDedicatedServer();
}

void UTBAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Seamless Travel은 LoadMap의 볼륨 복구를 거치지 않음
	// → 로비 시작 컷신의 오디오 페이드(StartCameraFade bShouldFadeAudio, 볼륨 0)가 전장까지 남지 않도록 복구
	if (FAudioDevice* AudioDevice = InWorld.GetAudioDeviceRaw())
	{
		AudioDevice->SetTransientPrimaryVolume(1.0f);
	}

	// 기본 Mix와 옵션 Mix 활성화, 활성 Mix의 버스 값만 실제 볼륨에 반영
	// 저장된 옵션 값 재적용은 옵션 화면 작업 시 추가 예정
	const UTBAudioSettings* Settings = GetDefault<UTBAudioSettings>();
	if (USoundControlBusMix* DefaultMix = Settings->DefaultControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::ActivateBusMix(this, DefaultMix);
	}
	if (USoundControlBusMix* UserMix = Settings->UserSettingsControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::ActivateBusMix(this, UserMix);
	}

	// 알림 소리 묶음 (매치 진행·1등·낮밤), 게임 코드가 방송한 이벤트를 아래 구독으로 받아 재생
	Announcements = Settings->Announcements.LoadSynchronous();

	BindLevelManager();
	BindAnnouncementEvents();
	SetMusicState(ResolveInitialMusicState());

	// 진행 중인 매치에 늦게 들어온 경우 시작 이벤트를 놓쳤으므로 남은 시간 감시만 시작
	if (CurrentMusicState == ETBMusicState::MatchPlaying)
	{
		StartMatchClock();
	}
}

void UTBAudioSubsystem::Deinitialize()
{
	// 덕킹 중 맵 이동 시 줄어든 배경음이 다음 맵까지 남지 않도록 해제
	if (MusicDuckCount > 0)
	{
		if (USoundControlBusMix* DuckMix = GetDefault<UTBAudioSettings>()->MusicDuckControlBusMix.LoadSynchronous())
		{
			UAudioModulationStatics::DeactivateBusMix(this, DuckMix);
		}
		MusicDuckCount = 0;
	}

	UnbindLevelManager();
	UnbindAnnouncementEvents();

	if (IsValid(CurrentMusic))
	{
		CurrentMusic->Stop();
	}
	CurrentMusic = nullptr;

	if (IsValid(CurrentAmbience))
	{
		CurrentAmbience->Stop();
	}
	CurrentAmbience = nullptr;

	Super::Deinitialize();
}

// 배경음 ----------------------

void UTBAudioSubsystem::SetMusicState(ETBMusicState NewState)
{
	if (NewState == CurrentMusicState)
	{
		return;
	}
	CurrentMusicState = NewState;

	const UTBAudioSettings* Settings = GetDefault<UTBAudioSettings>();
	const float FadeSeconds = Settings->MusicFadeSeconds;

	UpdateAmbience(NewState, FadeSeconds);

	// 이전 곡은 페이드아웃 후 bAutoDestroy로 자동 정리
	if (IsValid(CurrentMusic))
	{
		CurrentMusic->FadeOut(FadeSeconds, 0.0f);
	}
	CurrentMusic = nullptr;

	// 곡이 지정되지 않은 상태는 배경음 없이 종료
	const TSoftObjectPtr<USoundBase>* MusicEntry = Settings->MusicByState.Find(NewState);
	USoundBase* Music = MusicEntry ? MusicEntry->LoadSynchronous() : nullptr;
	if (!Music)
	{
		return;
	}

	// 맵 이동 시 Subsystem도 새로 생성되므로 곡 수명을 현재 맵에 고정
	CurrentMusic = UGameplayStatics::CreateSound2D(this, Music, 1.0f, 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition=*/false, /*bAutoDestroy=*/true);
	if (IsValid(CurrentMusic))
	{
		CurrentMusic->FadeIn(FadeSeconds);
	}
}

void UTBAudioSubsystem::UpdateAmbience(ETBMusicState NewState, float FadeSeconds)
{
	const TSoftObjectPtr<USoundBase>* AmbienceEntry = GetDefault<UTBAudioSettings>()->AmbienceByState.Find(NewState);
	USoundBase* Ambience = AmbienceEntry ? AmbienceEntry->LoadSynchronous() : nullptr;

	// 대기→진행처럼 같은 환경음이 이어지면 끊지 않음
	if (IsValid(CurrentAmbience) && CurrentAmbience->GetSound() == Ambience)
	{
		return;
	}

	if (IsValid(CurrentAmbience))
	{
		CurrentAmbience->FadeOut(FadeSeconds, 0.0f);
	}
	CurrentAmbience = nullptr;

	if (!Ambience)
	{
		return;
	}

	CurrentAmbience = UGameplayStatics::CreateSound2D(this, Ambience, 1.0f, 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition=*/false, /*bAutoDestroy=*/true);
	if (IsValid(CurrentAmbience))
	{
		CurrentAmbience->FadeIn(FadeSeconds);
	}
}

// 볼륨 ----------------------

void UTBAudioSubsystem::SetCategoryVolume(ETBVolumeCategory Category, float Volume)
{
	const float ClampedVolume = FMath::Clamp(Volume, 0.0f, 1.0f);

	const UTBAudioSettings* Settings = GetDefault<UTBAudioSettings>();
	USoundControlBusMix* UserMix = Settings->UserSettingsControlBusMix.LoadSynchronous();
	const TSoftObjectPtr<USoundControlBus>* BusEntry = Settings->VolumeControlBuses.Find(Category);
	USoundControlBus* Bus = BusEntry ? BusEntry->LoadSynchronous() : nullptr;
	if (!UserMix || !Bus)
	{
		return;
	}

	// 옵션 Mix에서 지정 버스 값만 갱신, 나머지 버스는 유지
	// 값 저장 방식은 옵션 화면 작업 시 결정 예정
	const FSoundControlBusMixStage Stage = UAudioModulationStatics::CreateBusMixStage(this, Bus, ClampedVolume);
	UAudioModulationStatics::UpdateMix(this, UserMix, { Stage });
}

// 덕킹 ----------------------

void UTBAudioSubsystem::BeginMusicDuck()
{
	// 첫 요청에서만 Mix 활성화, 중첩 요청은 카운트만 증가
	if (++MusicDuckCount != 1)
	{
		return;
	}

	// 감소·복구 속도는 Mix 에셋 Stage의 Attack·Release Time 사용
	if (USoundControlBusMix* DuckMix = GetDefault<UTBAudioSettings>()->MusicDuckControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::ActivateBusMix(this, DuckMix);
	}
}

void UTBAudioSubsystem::EndMusicDuck()
{
	// 짝이 맞지 않는 End 호출 방어
	if (MusicDuckCount == 0)
	{
		return;
	}

	// 마지막 요청 종료 시에만 복구
	if (--MusicDuckCount != 0)
	{
		return;
	}

	if (USoundControlBusMix* DuckMix = GetDefault<UTBAudioSettings>()->MusicDuckControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::DeactivateBusMix(this, DuckMix);
	}
}

// LevelManager 연동 ----------------------

void UTBAudioSubsystem::BindLevelManager()
{
	// 로비 맵 등 LevelManager가 없는 맵은 구독 생략
	ATBLevelManager* LevelManager = Cast<ATBLevelManager>(
		UGameplayStatics::GetActorOfClass(GetWorld(), ATBLevelManager::StaticClass()));
	if (!LevelManager)
	{
		return;
	}

	// 서버는 StartMatch·EndMatch, 클라이언트는 OnRep 경로로 같은 이벤트 수신
	MatchStartedHandle = LevelManager->OnMatchStartedEvent.AddUObject(this, &ThisClass::HandleMatchStarted);
	MatchEndedHandle = LevelManager->OnMatchEndedEvent.AddUObject(this, &ThisClass::HandleMatchEnded);
	BoundLevelManager = LevelManager;
}

void UTBAudioSubsystem::UnbindLevelManager()
{
	if (ATBLevelManager* LevelManager = BoundLevelManager.Get())
	{
		LevelManager->OnMatchStartedEvent.Remove(MatchStartedHandle);
		LevelManager->OnMatchEndedEvent.Remove(MatchEndedHandle);
	}

	MatchStartedHandle.Reset();
	MatchEndedHandle.Reset();
	BoundLevelManager.Reset();
}

void UTBAudioSubsystem::HandleMatchStarted()
{
	SetMusicState(ETBMusicState::MatchPlaying);

	if (Announcements)
	{
		PlayAnnouncement(Announcements->MatchStart);
	}
	StartMatchClock();
}

void UTBAudioSubsystem::HandleMatchEnded()
{
	SetMusicState(ETBMusicState::MatchEnded);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MatchClockTimer);
	}
	if (Announcements)
	{
		PlayAnnouncement(Announcements->TimeUp);
	}
}

// 알림 ----------------------

void UTBAudioSubsystem::PlayAnnouncement(const FTBAnnouncement& Announcement)
{
	// 스팅어와 아나운서 음성을 동시에 재생
	for (USoundBase* Sound : Announcement.Sounds)
	{
		UGameplayStatics::PlaySound2D(this, Sound);
	}
}

void UTBAudioSubsystem::StartMatchClock()
{
	UWorld* World = GetWorld();
	if (!World || !Announcements)
	{
		return;
	}
	LastClockSeconds = INDEX_NONE;
	World->GetTimerManager().SetTimer(MatchClockTimer, this, &ThisClass::TickMatchClock, 0.1f, true);
}

void UTBAudioSubsystem::TickMatchClock()
{
	const ATBLevelManager* LevelManager = BoundLevelManager.Get();
	if (!LevelManager || !Announcements || LevelManager->IsMatchEnded())
	{
		return;
	}

	// 초가 바뀐 순간에만 판정, 첫 측정은 기준값만 기록 (중간 합류 시 잘못 울리는 것 방지)
	const int32 Seconds = FMath::CeilToInt(LevelManager->GetMatchRemainingSeconds());
	if (Seconds == LastClockSeconds)
	{
		return;
	}
	const bool bFirstSample = LastClockSeconds == INDEX_NONE;
	LastClockSeconds = Seconds;
	if (bFirstSample)
	{
		return;
	}

	if (Seconds == Announcements->WarningSeconds)
	{
		PlayAnnouncement(Announcements->TimeWarning);
	}
	if (Seconds > 0 && Seconds <= Announcements->CountdownSeconds)
	{
		PlayAnnouncement(Announcements->CountdownTick);
	}
}

void UTBAudioSubsystem::BindAnnouncementEvents()
{
	SunStateHandle = ADayCycleController::OnSunStateChanged.AddUObject(this, &ThisClass::HandleSunStateChanged);

	// 로비 맵에만 있는 엔딩 연출
	if (ATBLobbyEndingDirector* Director = Cast<ATBLobbyEndingDirector>(
		UGameplayStatics::GetActorOfClass(GetWorld(), ATBLobbyEndingDirector::StaticClass())))
	{
		EndingStartedHandle = Director->OnLocalPlaybackStarted.AddUObject(this, &ThisClass::HandleEndingStarted);
		BoundEndingDirector = Director;
	}
}

void UTBAudioSubsystem::UnbindAnnouncementEvents()
{
	ADayCycleController::OnSunStateChanged.Remove(SunStateHandle);
	SunStateHandle.Reset();

	if (ATBLobbyEndingDirector* Director = BoundEndingDirector.Get())
	{
		Director->OnLocalPlaybackStarted.Remove(EndingStartedHandle);
	}
	EndingStartedHandle.Reset();
	BoundEndingDirector.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MatchClockTimer);
	}
}

void UTBAudioSubsystem::HandleSunStateChanged(UWorld* World, bool bSunUp)
{
	// 전역 방송이라 PIE 다중 창 등 다른 월드의 방송은 무시
	if (World != GetWorld() || !Announcements)
	{
		return;
	}
	PlayAnnouncement(bSunUp ? Announcements->Daybreak : Announcements->Nightfall);
}

void UTBAudioSubsystem::HandleEndingStarted()
{
	if (Announcements)
	{
		PlayAnnouncement(Announcements->Winner);
	}
}

ETBMusicState UTBAudioSubsystem::ResolveInitialMusicState() const
{
	// 설정된 메인 메뉴 맵과 현재 맵 이름 비교 (PIE 접두어 제거 후 비교)
	const TSoftObjectPtr<UWorld>& MainMenuMap = GetDefault<UTBAudioSettings>()->MainMenuMap;
	if (!MainMenuMap.IsNull()
		&& MainMenuMap.ToSoftObjectPath().GetAssetName() == UGameplayStatics::GetCurrentLevelName(GetWorld(), true))
	{
		return ETBMusicState::MainMenu;
	}

	// LobbyManager가 있는 맵을 대기 맵으로 판별 (TBPlayerState와 동일 기준)
	if (UGameplayStatics::GetActorOfClass(GetWorld(), ATBLobbyManager::StaticClass()))
	{
		return ETBMusicState::Lobby;
	}

	// 로비·전장이 아닌 테스트 맵은 배경음 없음
	const ATBLevelManager* LevelManager = BoundLevelManager.Get();
	if (!LevelManager)
	{
		return ETBMusicState::None;
	}

	// 늦게 접속한 클라이언트는 이벤트를 놓칠 수 있어 현재 매치 상태로 판단
	if (LevelManager->IsMatchEnded())
	{
		return ETBMusicState::MatchEnded;
	}
	return LevelManager->IsMatchStarted() ? ETBMusicState::MatchPlaying : ETBMusicState::MatchWaiting;
}
