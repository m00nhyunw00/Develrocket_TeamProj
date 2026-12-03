#include "Framework/TBMatchResultSubsystem.h"

#include "Data/TBCharacterClassData.h"
#include "Framework/TBPlayerState.h"

void UTBMatchResultSubsystem::SaveResult(const APlayerState* Winner, int32 InWinnerScore, int32 InPlayerCount)
{
	Clear();
	if (!IsValid(Winner))
	{
		return;
	}

	bHasPendingResult = true;
	WinnerId = Winner->GetUniqueId().IsValid() ? Winner->GetUniqueId().ToString() : FString();
	WinnerName = Winner->GetPlayerName();
	WinnerScore = InWinnerScore;
	PlayerCount = InPlayerCount;
	if (const ATBPlayerState* TBWinner = Cast<ATBPlayerState>(Winner))
	{
		WinnerClassData = TBWinner->GetClassData();
	}

	UE_LOG(LogTemp, Log, TEXT("[MatchResult] 1등 저장: %s (%d점, %d명)"), *WinnerName, WinnerScore, PlayerCount);
}

APlayerState* UTBMatchResultSubsystem::FindWinner(const TArray<TObjectPtr<APlayerState>>& PlayerArray) const
{
	if (!bHasPendingResult)
	{
		return nullptr;
	}

	// 1순위: 고유 ID (같은 사람이면 맵이 바뀌어도 동일)
	if (!WinnerId.IsEmpty())
	{
		for (APlayerState* PS : PlayerArray)
		{
			if (IsValid(PS) && PS->GetUniqueId().IsValid() && PS->GetUniqueId().ToString() == WinnerId)
			{
				return PS;
			}
		}
	}

	// 2순위: 이름 (온라인 서브시스템 없이 실행해 ID가 비어 있는 경우)
	for (APlayerState* PS : PlayerArray)
	{
		if (IsValid(PS) && PS->GetPlayerName() == WinnerName)
		{
			return PS;
		}
	}

	return nullptr;
}

void UTBMatchResultSubsystem::Clear()
{
	bHasPendingResult = false;
	WinnerId.Reset();
	WinnerName.Reset();
	WinnerScore = 0;
	PlayerCount = 0;
	WinnerClassData = nullptr;
}
