#include "Audio/TBAudioSubsystem.h"

#include "Audio/TBAudioSettings.h"
#include "AudioModulationStatics.h"
#include "Components/AudioComponent.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBLobbyManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "SoundControlBus.h"
#include "SoundControlBusMix.h"

// [이해] 에셋은 GetDefault<UTBAudioSettings>()로 읽고(Project Settings > Game > TB Audio), 소프트 포인터는 LoadSynchronous()로 로드

bool UTBAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	// 에디터 프리뷰·썸네일 월드는 제외하고 실제 게임 월드에만 생성
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}

	// [이해] 생성 시점에는 월드의 NetMode가 아직 정해지지 않았을 수 있어 전역 값으로 전용 서버를 판별
	return !IsRunningDedicatedServer();
}

void UTBAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// [이해] Lyra도 OnWorldBeginPlay에서 기본 Mix와 옵션 Mix를 활성화함. 활성화돼 있어야 버스 값이 실제 소리에 반영됨
	// [협업] 저장된 옵션 값을 다시 적용하는 건 옵션 화면 작업 때 여기에 추가
	const UTBAudioSettings* Settings = GetDefault<UTBAudioSettings>();
	if (USoundControlBusMix* DefaultMix = Settings->DefaultControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::ActivateBusMix(this, DefaultMix);
	}
	if (USoundControlBusMix* UserMix = Settings->UserSettingsControlBusMix.LoadSynchronous())
	{
		UAudioModulationStatics::ActivateBusMix(this, UserMix);
	}

	BindLevelManager();
	SetMusicState(ResolveInitialMusicState());
}

void UTBAudioSubsystem::Deinitialize()
{
	// 덕킹 중에 맵이 바뀌면 다음 맵까지 BGM이 줄어든 채로 남지 않도록 해제
	if (MusicDuckCount > 0)
	{
		if (USoundControlBusMix* DuckMix = GetDefault<UTBAudioSettings>()->MusicDuckControlBusMix.LoadSynchronous())
		{
			UAudioModulationStatics::DeactivateBusMix(this, DuckMix);
		}
		MusicDuckCount = 0;
	}

	UnbindLevelManager();

	if (IsValid(CurrentMusic))
	{
		CurrentMusic->Stop();
	}
	CurrentMusic = nullptr;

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

	// [이해] 2D 사운드 컴포넌트는 bAutoDestroy = true라 페이드아웃이 끝나면 스스로 정리됨
	if (IsValid(CurrentMusic))
	{
		CurrentMusic->FadeOut(FadeSeconds, 0.0f);
	}
	CurrentMusic = nullptr;

	// 지정하지 않은 상태면 배경음 없이 끝
	const TSoftObjectPtr<USoundBase>* MusicEntry = Settings->MusicByState.Find(NewState);
	USoundBase* Music = MusicEntry ? MusicEntry->LoadSynchronous() : nullptr;
	if (!Music)
	{
		return;
	}

	// [이해] bPersistAcrossLevelTransition = false: 맵이 바뀌면 이 Subsystem도 새로 생기므로 곡은 맵에 묶어 둠
	CurrentMusic = UGameplayStatics::CreateSound2D(this, Music, 1.0f, 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition=*/false, /*bAutoDestroy=*/true);
	if (IsValid(CurrentMusic))
	{
		CurrentMusic->FadeIn(FadeSeconds);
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

	// [이해] Lyra의 ULyraSettingsLocal::SetVolumeForControlBus와 같은 흐름. 넘긴 버스의 값만 바뀌고 나머지는 유지
	// [협업] 값 저장(GameUserSettings 등)은 옵션 화면 작업 때 결정
	const FSoundControlBusMixStage Stage = UAudioModulationStatics::CreateBusMixStage(this, Bus, ClampedVolume);
	UAudioModulationStatics::UpdateMix(this, UserMix, { Stage });
}

// 덕킹 ----------------------

void UTBAudioSubsystem::BeginMusicDuck()
{
	// 첫 요청에서만 활성화, 겹친 요청은 카운트만 증가
	if (++MusicDuckCount != 1)
	{
		return;
	}

	// [이해] 줄어드는 속도는 Mix 에셋 Stage의 Attack Time, 복구 속도는 Release Time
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

	// 마지막 요청이 끝났을 때만 복구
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
	// 로비 맵 등 LevelManager가 없는 맵이면 구독하지 않음
	ATBLevelManager* LevelManager = Cast<ATBLevelManager>(
		UGameplayStatics::GetActorOfClass(GetWorld(), ATBLevelManager::StaticClass()));
	if (!LevelManager)
	{
		return;
	}

	// [이해] 서버는 StartMatch/EndMatch에서, 클라는 복제(OnRep)로 같은 이벤트를 받음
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
}

void UTBAudioSubsystem::HandleMatchEnded()
{
	SetMusicState(ETBMusicState::MatchEnded);
}

ETBMusicState UTBAudioSubsystem::ResolveInitialMusicState() const
{
	// 대기 맵은 LobbyManager가 있는 맵 (TBPlayerState와 같은 판별 방식)
	if (UGameplayStatics::GetActorOfClass(GetWorld(), ATBLobbyManager::StaticClass()))
	{
		return ETBMusicState::Lobby;
	}

	// 로비도 전장도 아닌 테스트 맵은 배경음 없음
	const ATBLevelManager* LevelManager = BoundLevelManager.Get();
	if (!LevelManager)
	{
		return ETBMusicState::None;
	}

	// [이해] 늦게 접속한 클라는 OnRep이 이미 지나간 뒤라 이벤트를 못 받을 수 있음 → 현재 값으로 판단
	if (LevelManager->IsMatchEnded())
	{
		return ETBMusicState::MatchEnded;
	}
	return LevelManager->IsMatchStarted() ? ETBMusicState::MatchPlaying : ETBMusicState::MatchWaiting;
}
