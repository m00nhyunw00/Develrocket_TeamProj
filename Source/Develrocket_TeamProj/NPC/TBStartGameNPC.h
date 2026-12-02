#pragma once

#include "CoreMinimal.h"
#include "NPC/TBNPCBase.h"
#include "TBStartGameNPC.generated.h"

class ATBLobbyManager;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBStartGameNPC : public ATBNPCBase
{
	GENERATED_BODY()

public:
	ATBStartGameNPC();

	virtual bool CanInteract_Implementation(AActor* InteractInstigator) const override;
	virtual void Interact_Implementation(AActor* InteractInstigator) override;

	// 게임 시작 연출은 LobbyManager의 시작 컷신이 모두에게 재생하므로, 상호작용한 클라 전용 로컬 재생은 끔
	virtual void InteractLocal_Implementation(AActor* InteractInstigator) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// [로컬] 준비 목록이 바뀔 때마다: 시작 조건(최소 인원 + 전원 준비)을 만족하면 불타오름
	// 복제된 목록으로 각 머신이 같은 결론을 내므로 모두의 화면에서 함께 켜짐
	void HandleLobbyChanged();

	// 상호작용한 Pawn이 리슨 서버 호스트의 Pawn인지
	static bool IsHostPawn(const AActor* InteractInstigator);

	TWeakObjectPtr<ATBLobbyManager> CachedLobbyManager;
};