#pragma once

#include "CoreMinimal.h"
#include "TBAudioTypes.generated.h"

// 맵·매치 진행 단계별 배경음 상태
// [이해] 상태 하나에 곡 하나를 대응시키고, 상태가 바뀔 때만 곡을 교체(크로스페이드)
UENUM(BlueprintType)
enum class ETBMusicState : uint8
{
	None,          // 배경음 없음
	Lobby,         // 대기 맵 (L_MatchWait, LobbyManager가 있는 맵)
	MatchWaiting,  // 전장 입장 후 START 전
	MatchPlaying,  // 매치 진행 중
	MatchEnded     // 시간 종료 후 로비 이동 전
};

// 옵션 화면에서 따로 조절하는 볼륨 분류
// [협업] 에디터의 Control Bus(CB_Master, CB_BGM ...)·SoundClass(SC_*)와 1:1로 대응. 항목을 늘리면 둘 다 추가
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
