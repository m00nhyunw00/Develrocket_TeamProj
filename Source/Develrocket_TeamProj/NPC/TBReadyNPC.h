#pragma once

#include "CoreMinimal.h"
#include "NPC/TBNPCBase.h"
#include "TBReadyNPC.generated.h"

class ATBLobbyManager;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBReadyNPC : public ATBNPCBase
{
	GENERATED_BODY()
	
public:
	ATBReadyNPC();
	
	virtual void Interact_Implementation(AActor* InteractInstigator) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// [로컬] 준비 목록이 바뀔 때마다: "이 화면의 플레이어"가 준비완료면 불타오름
	void HandleLobbyChanged();

	// 맵의 LobbyManager를 한 번 찾아서 캐시
	ATBLobbyManager* FindLobbyManager();
	
	TWeakObjectPtr<ATBLobbyManager> CachedLobbyManager;
	
};
