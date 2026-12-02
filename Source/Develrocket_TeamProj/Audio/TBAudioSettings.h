#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Audio/TBAudioTypes.h"
#include "TBAudioSettings.generated.h"

class USoundBase;
class USoundControlBus;
class USoundControlBusMix;
class UTBAnnouncementSet;
class UWorld;

// 오디오 Subsystem이 참조하는 에셋 목록, Project Settings > Game > TB Audio에서 지정
// 값은 Config/DefaultGame.ini에 저장되므로 변경 시 ini 함께 커밋
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "TB Audio"))
class DEVELROCKET_TEAMPROJ_API UTBAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTBAudioSettings();

	// 배경음 ----------------------

	// 상태별 재생 곡, 미지정 상태로 전환 시 배경음 정지
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TMap<ETBMusicState, TSoftObjectPtr<USoundBase>> MusicByState;

	// 메인 메뉴로 판별할 맵, 이 맵에 진입하면 MainMenu 상태 곡 재생
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TSoftObjectPtr<UWorld> MainMenuMap;

	// 곡 교체 시 이전 곡 페이드아웃·새 곡 페이드인 시간
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float MusicFadeSeconds = 1.5f;

	// 볼륨 (Audio Modulation) ----------------------
	// SoundClass가 Control Bus 값을 볼륨으로 사용, 활성 Mix들의 값을 곱해 최종 버스 값 결정

	// 평소 상태의 기본 버스 값, 맵 시작 시 활성화
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundControlBusMix> DefaultControlBusMix;

	// 옵션 화면 볼륨을 담는 Mix, 옵션 변경 시 해당 버스 값만 갱신
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundControlBusMix> UserSettingsControlBusMix;

	// 볼륨 분류별 Control Bus
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TMap<ETBVolumeCategory, TSoftObjectPtr<USoundControlBus>> VolumeControlBuses;

	// 덕킹 ----------------------

	// 연출 중 배경음 감소용 Mix (예: 흡혈 시퀀스)
	UPROPERTY(Config, EditAnywhere, Category = "Ducking")
	TSoftObjectPtr<USoundControlBusMix> MusicDuckControlBusMix;

	// 환경음 ----------------------

	// 배경음과 같은 상태 기준으로 깔리는 환경음 루프, 미지정 상태는 환경음 없음
	UPROPERTY(Config, EditAnywhere, Category = "Ambience")
	TMap<ETBMusicState, TSoftObjectPtr<USoundBase>> AmbienceByState;

	// 알림 ----------------------

	// 매치 진행·1등·낮밤 알림 소리 묶음 (데이터 에셋), TBAudioSubsystem이 이벤트를 구독해 재생
	UPROPERTY(Config, EditAnywhere, Category = "Announcements")
	TSoftObjectPtr<UTBAnnouncementSet> Announcements;
};
