#include "Components/TBBloodAbsorptionComponent.h"

#include "Character/Player/TBPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

UTBBloodAbsorptionComponent::UTBBloodAbsorptionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
	PrimaryComponentTick.TickInterval = 0.12f;

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DefaultTrail(
		TEXT("/Game/_Assets/_Modified/BloodBullet/Niagara/NS_BloodBullet_Trail.NS_BloodBullet_Trail"));
	TrailSystem = DefaultTrail.Object;
}

void UTBBloodAbsorptionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (!TrailSystem || !World || !World->IsGameWorld()) return;

	const FVector Source = GetComponentLocation();
	const double EntryRadiusSquared = FMath::Square(TriggerRadius);
	// 재진입 판정 여유 거리로 경계에서 효과가 연속 재시작되는 현상 방지
	const double ExitRadiusSquared = FMath::Square(TriggerRadius + 45.0f);
	ATBPlayer* Player = CurrentVisitor.Get();
	if (!Player || !Player->IsLocallyControlled() || Player->IsDead()
		|| FVector::DistSquared(Player->GetActorLocation(), Source) > ExitRadiusSquared)
	{
		CurrentVisitor.Reset();
		double ClosestDistanceSquared = EntryRadiusSquared;
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			ATBPlayer* Candidate = Controller && Controller->GetLocalPlayer() ? Controller->GetPawn<ATBPlayer>() : nullptr;
			if (!IsValid(Candidate) || Candidate->IsDead()) continue;

			const double DistanceSquared = FVector::DistSquared(Candidate->GetActorLocation(), Source);
			if (DistanceSquared <= ClosestDistanceSquared)
			{
				CurrentVisitor = Candidate;
				ClosestDistanceSquared = DistanceSquared;
			}
		}

		Player = CurrentVisitor.Get();
		if (!Player) return;
		FlowEndTime = World->GetTimeSeconds() + FlowDuration;
	}

	if (World->GetTimeSeconds() >= FlowEndTime) return;

	const FVector Target = Player->GetActorTransform().TransformPositionNoScale(TargetOffset);
	const FVector Direction = Target - Source;
	if (Direction.IsNearlyZero()) return;

	UNiagaraComponent* Trail = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TrailSystem, Source,
		Direction.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::None, false);
	if (!Trail) return;
	Trail->SetCustomTimeDilation(0.65f);

	Trail->SetVariablePosition(TEXT("User.TrailStart"), Source);
	Trail->SetVariablePosition(TEXT("User.TrailEnd"), Target);
	Trail->Activate(true);
}
