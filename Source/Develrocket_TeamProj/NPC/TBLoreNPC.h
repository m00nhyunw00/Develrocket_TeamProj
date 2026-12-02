#pragma once

#include "CoreMinimal.h"
#include "NPC/TBNPCBase.h"
#include "TBLoreNPC.generated.h"

class UTBDialogueWidget;
class USoundBase;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBLoreNPC : public ATBNPCBase
{
	GENERATED_BODY()
	
public:
	ATBLoreNPC();
	
	virtual void Interact_Implementation(AActor* InteractInstigator) override;
	virtual void InteractLocal_Implementation(AActor* InteractInstigator) override;
	
protected:
	// 대화 -------------------
	
	// 대화를 띄울 위젯 
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue")
	TSubclassOf<UTBDialogueWidget> DialogueWidgetClass;
	
	// 이 NPC의 대사
	UPROPERTY(EditAnywhere, Category = "Dialogue", meta=(MultiLine = true))
	TArray<FText> DialogueLines;

	// 대사 음성 (DialogueLines와 같은 순서, 플레이어가 넘기면 끊고 다음 음성 재생)
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	TArray<TObjectPtr<USoundBase>> DialogueVoices;
	
private:
	// 지금 떠 있는 대화 위젯 (중복 생성 방지)
	TWeakObjectPtr<UTBDialogueWidget> ActiveDialogue;
	
};