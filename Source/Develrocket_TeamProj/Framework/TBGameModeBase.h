#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TBGameModeBase.generated.h"

// Seamless Travel로 넘어온 플레이어 알림 (이 경우 엔진의 PostLogin 이벤트가 오지 않음)
DECLARE_MULTICAST_DELEGATE_TwoParams(FTBSeamlessTravelPlayerEvent, AGameModeBase* /*GameMode*/, APlayerController* /*NewPlayer*/);

// 폰 클래스를 PlayerState의 직업 데이터에서 결정하는 공통 GameMode
UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATBGameModeBase();

	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;

	// 로그인 시 로비에서 고른 직업 복원 (폰 스폰 전)
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
		const FString& Options, const FString& Portal = TEXT("")) override;

	// [서버] Seamless Travel로 넘어온 플레이어 처리 후 SeamlessTravelPlayerEvent 알림
	virtual void HandleSeamlessTravelPlayer(AController*& C) override;

	// [서버] 현재 직업 데이터로 제자리 재스폰 (기존 폰은 제거)
	void RespawnPlayerInPlace(APlayerController* PlayerController);

	// [서버] 로비 ↔ 전장 Seamless Travel 도착 (PostLogin 대신). 매니저들이 PostLogin과 같은 핸들러로 구독
	static FTBSeamlessTravelPlayerEvent SeamlessTravelPlayerEvent;

protected:
	// Seamless Travel은 InitNewPlayer를 거치지 않음 → 여기서 직업 복원 (새 PlayerState 생성 후, 폰 스폰 전)
	virtual void InitSeamlessTravelPlayer(AController* NewController) override;

	// 보관된 직업을 PlayerState에 복원 (InitNewPlayer, InitSeamlessTravelPlayer 공용)
	void RestoreSelectedClass(APlayerController* PlayerController, const FUniqueNetIdRepl& UniqueId) const;

	// [서버] 폰이 스폰·빙의된 직후 호출 (직업 교체로 폰이 바뀔 때마다 다시 호출됨)
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;

	// true면 이 GameMode의 플레이어에게 로비(State.Lobby) 태그를 부여 → 피격 무시 + 혈액 비용 면제
	// 또한 보관된 직업을 복원하지 않음 (로비는 매번 새로 선택)
	// 로비 BP(BP_LobbyGameMode)에서만 켬
	UPROPERTY(EditDefaultsOnly, Category = "Rules")
	bool bApplyLobbyRules = false;
};
