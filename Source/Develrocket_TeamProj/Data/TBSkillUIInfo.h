#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TBSkillUIInfo.generated.h"

class UTexture2D;

// HUD 스킬 슬롯 한 칸에 표시할 정보 (직업 DataAsset에서 채움)
USTRUCT(BlueprintType)
struct FTBSkillUIInfo
{
	GENERATED_BODY()

	// 슬롯 아이콘
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	TObjectPtr<UTexture2D> Icon;

	// 키 표시 ("Q", "E", "Shift", "RMB")
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	FText Key;

	// 지정하면 Key 글자 대신 이 이미지로 키 표시 (예: 마우스 우클릭)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	TObjectPtr<UTexture2D> KeyIcon;

	// 이 태그가 ASC에 붙어 있는 동안 쿨다운으로 표시
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	FGameplayTag CooldownTag;

	// 이 태그가 ASC에 붙어 있는 동안 아이콘 표면에 불타는 연출 (예: 블랙우드 Empower → State.Empowered)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill")
	FGameplayTag ActiveTag;
};
