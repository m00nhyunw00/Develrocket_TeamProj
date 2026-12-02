#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TBAnnouncementSet.generated.h"

class USoundBase;

// 알림 한 번에 동시에 재생할 소리 (스팅어 + 아나운서 음성 등)
USTRUCT(BlueprintType)
struct FTBAnnouncement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TArray<TObjectPtr<USoundBase>> Sounds;
};

// 매치 진행·월드 상태 알림 소리 묶음 (Lyra의 Accolade 데이터와 같은 역할)
// 게임 코드는 이벤트만 방송하고, TBAudioSubsystem이 구독해 이 에셋의 소리를 화면 기준 2D로 재생
// TB Audio 설정(Project Settings > Game > TB Audio)의 Announcements에 지정
UCLASS(BlueprintType)
class DEVELROCKET_TEAMPROJ_API UTBAnnouncementSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// 매치 시작 (LevelManager OnMatchStarted)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match")
	FTBAnnouncement MatchStart;

	// 남은 시간이 WarningSeconds가 된 순간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match")
	FTBAnnouncement TimeWarning;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ClampMin = "1"))
	int32 WarningSeconds = 30;

	// 마지막 CountdownSeconds초 동안 매초
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match")
	FTBAnnouncement CountdownTick;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ClampMin = "0"))
	int32 CountdownSeconds = 5;

	// 시간 종료 (LevelManager OnMatchEnded)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match")
	FTBAnnouncement TimeUp;

	// 로비 엔딩에서 1등 발표 (LobbyEndingDirector 로컬 재생 시작)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match")
	FTBAnnouncement Winner;

	// 해가 진 순간·뜬 순간 (DayCycleController)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World")
	FTBAnnouncement Nightfall;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World")
	FTBAnnouncement Daybreak;
};
