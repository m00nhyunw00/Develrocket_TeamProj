#pragma once

#include "CoreMinimal.h"
#include "TBGuideEntry.generated.h"

class UTexture2D;

// 가이드 화면 한 줄에 표시할 정보
USTRUCT(BlueprintType)
struct FTBGuideEntry
{
	GENERATED_BODY()
	
	// 직업 DA Skill 배열
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide", meta=(ClampMin = "-1"))
	int32 SkillSlotIndex = INDEX_NONE;
	
	// 항목 아이콘 
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide")
	TObjectPtr<UTexture2D> Icon;

	// 키 표시 ("Q", "E", "Shift"), 패시브처럼 키가 없으면 비움
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide")
	FText Key;

	// 지정하면 Key 글자 대신 이 이미지로 표시 (예: 마우스 우클릭)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide")
	TObjectPtr<UTexture2D> KeyIcon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide")
	FText Title;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide", meta = (MultiLine = true))
	FText Description;
};