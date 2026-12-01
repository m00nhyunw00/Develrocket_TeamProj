#pragma once

#include "CoreMinimal.h"
#include "TBPowerGaugeSettings.generated.h"

USTRUCT()
struct FTBPowerGaugeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "1.0"))
	float MaxPowerPoints = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "0.0", ToolTip = "Power points gained per point of Blood lost by the target."))
	float PowerPerDamage = 1.0f;

	// 0.5는 피해량 +50%
	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "0.0"))
	float MaxPowerDamageBonus = 0.50f;

	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "0.0", Units = "s"))
	float PowerDecayDelay = 4.0f;

	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "0.0"))
	float PowerDecayPerSecond = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Power Gauge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PowerRetentionOnDeath = 0.30f;
};
