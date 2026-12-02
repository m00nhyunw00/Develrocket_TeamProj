#pragma once

#include "CoreMinimal.h"
#include "TBAudioTypes.generated.h"

class USoundBase;

namespace TBAudio
{
	// 후보 중 하나를 무작위 선택 (같은 소리 반복감 감소), 비어 있으면 nullptr
	inline USoundBase* PickRandom(const TArray<TObjectPtr<USoundBase>>& Sounds)
	{
		return Sounds.IsEmpty() ? nullptr : Sounds[FMath::RandRange(0, Sounds.Num() - 1)].Get();
	}
}

// 맵·매치 진행 단계별 배경음 상태, 상태마다 곡 하나 대응
UENUM(BlueprintType)
enum class ETBMusicState : uint8
{
	None,          // 배경음 없음
	MainMenu,      // 메인 메뉴 맵 (TB Audio 설정의 MainMenuMap)
	Lobby,         // 대기 맵 (L_MatchWait, LobbyManager가 있는 맵)
	MatchWaiting,  // 전장 입장 후 START 전
	MatchPlaying,  // 매치 진행 중
	MatchEnded     // 시간 종료 후 로비 이동 전
};

// 옵션 화면에서 개별 조절하는 볼륨 분류
// Control Bus(CB_*)·SoundClass(SC_*)와 1:1 대응, 항목 추가 시 두 에셋도 함께 추가
UENUM(BlueprintType)
enum class ETBVolumeCategory : uint8
{
	Master,
	BGM,
	SFX,
	UI,
	Voice,
	Ambience
};
