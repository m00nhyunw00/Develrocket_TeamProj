#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TBGameModeBase.generated.h"

// 폰 클래스를 PlayerState의 직업 데이터에서 결정하는 공통 GameMode
UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;

	// 로그인 시 로비에서 고른 직업 복원 (폰 스폰 전)
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
		const FString& Options, const FString& Portal = TEXT("")) override;

	// [서버] 현재 직업 데이터로 제자리 재스폰 (기존 폰은 제거)
	void RespawnPlayerInPlace(APlayerController* PlayerController);

protected:
	// [서버] 폰이 스폰·빙의된 직후 호출 (직업 교체로 폰이 바뀔 때마다 다시 호출됨)
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;

	// true면 이 GameMode의 플레이어에게 로비(State.Lobby) 태그를 부여 → 피격 무시 + 혈액 비용 면제
	// 또한 보관된 직업을 복원하지 않음 (로비는 매번 새로 선택)
	// 로비 BP(BP_LobbyGameMode)에서만 켬
	UPROPERTY(EditDefaultsOnly, Category = "Rules")
	bool bApplyLobbyRules = false;
};
