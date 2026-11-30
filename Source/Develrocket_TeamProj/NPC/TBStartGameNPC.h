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

	// 반응 몽타주는 Multicast로 모두에게 재생하므로, 상호작용한 클라 전용 로컬 재생은 끔
	virtual void InteractLocal_Implementation(AActor* InteractInstigator) override;

protected:
	virtual void BeginPlay() override;

private:
	// [모든 머신] 게임 시작 반응 몽타주 재생 (서버가 호출)
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayStartReact();

	// 상호작용한 Pawn이 리슨 서버 호스트의 Pawn인지
	static bool IsHostPawn(const AActor* InteractInstigator);

	TWeakObjectPtr<ATBLobbyManager> CachedLobbyManager;
};