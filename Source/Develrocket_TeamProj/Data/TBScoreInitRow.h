#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TBScoreInitRow.generated.h"

USTRUCT(BlueprintType)
struct FTBScoreInitRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Score", meta=(ClampMin="1"))
	int32 PointsPerFragment = 5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Score", meta=(TitleProperty="Key"))
	TMap<FName, int32> FragmentsByReward;
};
