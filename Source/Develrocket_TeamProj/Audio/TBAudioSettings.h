#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Audio/TBAudioTypes.h"
#include "TBAudioSettings.generated.h"

class USoundBase;
class USoundControlBus;
class USoundControlBusMix;

// 오디오 Subsystem이 참조할 에셋 목록 (Lyra의 ULyraAudioSettings와 같은 역할)
// [이해] Subsystem은 에디터에서 값을 넣을 디테일 패널이 없음 → Project Settings > Game > TB Audio 에서 지정
// [협업] 값은 Config/DefaultGame.ini 에 저장되므로 변경 시 ini도 함께 커밋
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "TB Audio"))
class DEVELROCKET_TEAMPROJ_API UTBAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTBAudioSettings();

	// 배경음 ----------------------

	// 상태별로 재생할 곡. 지정하지 않은 상태로 바뀌면 배경음을 끔
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TMap<ETBMusicState, TSoftObjectPtr<USoundBase>> MusicByState;

	// 곡 교체 시 이전 곡 페이드아웃 / 새 곡 페이드인 시간
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float MusicFadeSeconds = 1.5f;

	// 볼륨 (Audio Modulation) ----------------------
	// [이해] Control Bus = 볼륨 값 하나를 들고 있는 "버스". SoundClass가 이 버스를 바라보고 볼륨을 따라감
	// [이해] Control Bus Mix = "어느 버스를 몇으로" 목록. 활성화된 Mix들의 값이 곱해져 최종 버스 값이 됨

	// 평소 상태의 버스 값 (전부 1.0). 맵 시작 시 활성화
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundControlBusMix> DefaultControlBusMix;

	// 옵션 화면 값을 담는 Mix. 맵 시작 시 활성화, 옵션 변경 시 이 Mix의 해당 버스 값만 갱신
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TSoftObjectPtr<USoundControlBusMix> UserSettingsControlBusMix;

	// 볼륨 분류별 Control Bus
	UPROPERTY(Config, EditAnywhere, Category = "Volume")
	TMap<ETBVolumeCategory, TSoftObjectPtr<USoundControlBus>> VolumeControlBuses;

	// 덕킹 ----------------------

	// 연출 중 배경음을 줄일 때 활성화할 Mix (예: 흡혈 시퀀스)
	UPROPERTY(Config, EditAnywhere, Category = "Ducking")
	TSoftObjectPtr<USoundControlBusMix> MusicDuckControlBusMix;
};
