#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TBMatchResultSubsystem.generated.h"

class APlayerState;
class UTBCharacterClassData;

// 전장에서 끝난 매치 결과를 로비 엔딩까지 들고 가는 보관함 (서버 전용)
// 맵 이동 시 PlayerState가 새로 생성되므로 고유 ID 문자열로 보관 후 로비에서 다시 찾음
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBMatchResultSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// [서버] 1등 저장 (전장 LevelManager가 시간 종료 시 호출)
	void SaveResult(const APlayerState* Winner, int32 WinnerScore, int32 PlayerCount);

	bool HasPendingResult() const { return bHasPendingResult; }
	int32 GetPlayerCount() const { return PlayerCount; }
	const FString& GetWinnerName() const { return WinnerName; }

	// 1등이 전장에서 쓴 직업 (로비 엔딩에서 1등을 이 직업으로 다시 스폰)
	const UTBCharacterClassData* GetWinnerClassData() const { return WinnerClassData; }

	// 로비의 새 PlayerState 중 저장된 1등 찾기 (못 찾으면 nullptr)
	APlayerState* FindWinner(const TArray<TObjectPtr<APlayerState>>& PlayerArray) const;

	// 엔딩을 한 번 재생했으면 비움 (로비 재입장 시 반복 재생 방지)
	void Clear();

	// [모든 머신] 매치가 시간 종료로 끝났음을 이 클라에 기록 → 로비 도착 시 직업 선택 창을 자동으로 띄우지 않음
	// (위의 결과 보관은 서버 전용, 이 값은 각 클라의 GameInstance에 따로 있음)
	void MarkReturningFromMatch() { bReturningFromMatch = true; }

	// 로비 HUD가 한 번 읽고 지움 (다음 로비 입장에는 영향 없음)
	bool ConsumeReturningFromMatch()
	{
		const bool bWasReturning = bReturningFromMatch;
		bReturningFromMatch = false;
		return bWasReturning;
	}

private:
	bool bReturningFromMatch = false;

	bool bHasPendingResult = false;
	FString WinnerId;     // FUniqueNetIdRepl::ToString()
	FString WinnerName;   // ID가 비어 있는 실행 환경 대비
	int32 WinnerScore = 0;
	int32 PlayerCount = 0;

	UPROPERTY()
	TObjectPtr<const UTBCharacterClassData> WinnerClassData;
};
