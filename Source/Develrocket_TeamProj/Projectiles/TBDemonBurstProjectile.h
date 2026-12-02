#pragma once

#include "Projectiles/TBProjectile.h"
#include "TBDemonBurstProjectile.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBDemonBurstProjectile : public ATBProjectile
{
	GENERATED_BODY()

public:
	ATBDemonBurstProjectile();
	bool ConfigureFlight(float Speed, UNiagaraSystem* Effect);
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_FlightEffect();

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> FlightVisual;

	UPROPERTY(ReplicatedUsing = OnRep_FlightEffect)
	TObjectPtr<UNiagaraSystem> FlightEffect;
};
