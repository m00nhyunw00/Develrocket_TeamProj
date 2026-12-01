#include "Components/TBBloodAbsorptionComponent.h"

#include "Character/Player/TBPlayer.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ProximityCheckInterval = 0.12f;

	void ConfigureFragmentMesh(UStaticMeshComponent& Component, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		Component.SetMobility(EComponentMobility::Movable);
		Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component.SetGenerateOverlapEvents(false);
		Component.SetCanEverAffectNavigation(false);
		Component.SetCastShadow(false);
		Component.SetReceivesDecals(false);
		Component.SetHiddenInGame(true);
		Component.SetStaticMesh(Mesh);
		Component.SetMaterial(0, Material);
	}
}

UTBBloodAbsorptionComponent::UTBBloodAbsorptionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
	PrimaryComponentTick.TickInterval = ProximityCheckInterval;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultFragmentMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultTrailMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultFragmentMaterial(
		TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultTrailMaterial(
		TEXT("/Engine/VREditor/LaserPointer/LaserPointerMaterial.LaserPointerMaterial"));
	FragmentMesh = DefaultFragmentMesh.Object;
	TrailMesh = DefaultTrailMesh.Object;
	FragmentMaterial = DefaultFragmentMaterial.Object;
	TrailMaterial = DefaultTrailMaterial.Object;
}

void UTBBloodAbsorptionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	const FVector Source = GetComponentLocation();
	const double EntryRadiusSquared = FMath::Square(TriggerRadius);
	// 재진입 판정 여유 거리로 경계에서 효과가 연속 재시작되는 현상 방지
	const double ExitRadiusSquared = FMath::Square(TriggerRadius + 45.0f);
	ATBPlayer* Player = CurrentVisitor.Get();
	if (!Player || !Player->IsLocallyControlled() || Player->IsDead()
		|| FVector::DistSquared(Player->GetActorLocation(), Source) > ExitRadiusSquared)
	{
		ClearFlow();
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
		StartFlow(Source, Player->GetActorTransform().TransformPositionNoScale(TargetOffset));
		return;
	}

	if (!Fragments.IsEmpty())
	{
		UpdateFlow(DeltaTime, Source, Player->GetActorTransform().TransformPositionNoScale(TargetOffset));
	}
}

void UTBBloodAbsorptionComponent::StartFlow(const FVector& Source, const FVector& Target)
{
	const FVector Direction = Target - Source;
	AActor* Owner = GetOwner();
	if (Direction.IsNearlyZero() || !Owner || !FragmentMesh || !TrailMesh || !FragmentMaterial || !TrailMaterial) return;

	UMaterialInstanceDynamic* HeadMaterial = UMaterialInstanceDynamic::Create(FragmentMaterial, this);
	HeadMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(3.2f, 0.075f, 0.045f));
	UMaterialInstanceDynamic* TailMaterial = UMaterialInstanceDynamic::Create(TrailMaterial, this);
	TailMaterial->SetVectorParameterValue(TEXT("LaserColor"), FLinearColor(0.58f, 0.012f, 0.025f));

	FRandomStream Random(static_cast<int32>(GetTypeHash(FGuid::NewGuid())));
	FVector Side, Up;
	Direction.GetSafeNormal().FindBestAxisVectors(Side, Up);
	const float Duration = FMath::Max(FlowDuration, 0.1f);
	const int32 Count = FMath::Clamp(FragmentCount, 1, 32);
	const double Spread = FMath::Min<double>(CurveSpread, Direction.Size() * 0.62);
	const double StartAngle = Random.FRandRange(0.0f, 2.0f * PI);
	Fragments.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Angle = StartAngle + Index * 2.399963 + Random.FRandRange(-0.4f, 0.4f);
		const double Twist = Angle + Random.FRandRange(-2.5f, 2.5f);
		const FVector LaunchSide = Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
		const FVector ArrivalSide = Side * FMath::Cos(Twist) + Up * FMath::Sin(Twist);
		const float TravelTime = Duration * Random.FRandRange(0.44f, 0.68f);
		const float LaunchWindow = Duration - TravelTime;
		const float LaunchFraction = (Index + Random.FRandRange(0.0f, 0.85f)) / Count;

		UStaticMeshComponent* Head = NewObject<UStaticMeshComponent>(Owner,
			MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), TEXT("BloodFragmentHead")), RF_Transient);
		ConfigureFragmentMesh(*Head, FragmentMesh, HeadMaterial);
		Head->RegisterComponent();

		USplineMeshComponent* Trail = NewObject<USplineMeshComponent>(Owner,
			MakeUniqueObjectName(Owner, USplineMeshComponent::StaticClass(), TEXT("BloodFragmentTrail")), RF_Transient);
		ConfigureFragmentMesh(*Trail, TrailMesh, TailMaterial);
		Trail->SetForwardAxis(ESplineMeshAxis::Z, false);
		Trail->RegisterComponent();

		Fragments.Add({Head, Trail, LaunchSide * Random.FRandRange(4.0f, 15.0f),
			LaunchSide * (Spread * Random.FRandRange(0.60f, 1.32f)),
			ArrivalSide * (Spread * Random.FRandRange(0.32f, 0.95f)),
			LaunchFraction * LaunchWindow, TravelTime, Random.FRandRange(6.0f, 15.0f), Random.FRandRange(1.8f, 4.6f)});
	}

	FlowAge = 0.0f;
	SetComponentTickIntervalAndCooldown(0.0f);
}

void UTBBloodAbsorptionComponent::UpdateFlow(float DeltaTime, const FVector& Source, const FVector& Target)
{
	FlowAge += DeltaTime;
	if (FlowAge >= FMath::Max(FlowDuration, 0.1f))
	{
		ClearFlow();
		return;
	}

	for (const FFragment& Fragment : Fragments)
	{
		UStaticMeshComponent* Head = Fragment.Head.Get();
		USplineMeshComponent* Trail = Fragment.Trail.Get();
		if (!Head || !Trail) continue;

		const float Life = (FlowAge - Fragment.Delay) / Fragment.TravelTime;
		const bool bFragmentVisible = Life > 0.0f && Life < 1.0f;
		Head->SetHiddenInGame(!bFragmentVisible);
		Trail->SetHiddenInGame(!bFragmentVisible);
		if (!bFragmentVisible) continue;

		const FVector Start = Source + Fragment.LaunchOffset;
		const FVector StartTangent = 3.0 * (FMath::Lerp(Start, Target, 0.22) + Fragment.FirstBend - Start);
		const FVector EndTangent = 3.0 * (Target - FMath::Lerp(Start, Target, 0.70) - Fragment.SecondBend);
		const float Progress = FMath::Pow(Life, 1.28f);
		const float TailProgress = FMath::Max(0.0f, Progress - 0.23f);
		const FVector HeadPosition = FMath::CubicInterp(Start, StartTangent, Target, EndTangent, Progress);
		const FVector HeadTangent = FMath::CubicInterpDerivative(Start, StartTangent, Target, EndTangent, Progress);
		const float Size = FMath::Clamp((1.0f - Life) * 5.0f, 0.0f, 1.0f);
		Head->SetWorldTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, HeadTangent.GetSafeNormal()), HeadPosition,
			FVector(Fragment.Width * 0.01f, Fragment.Width * 0.007f, Fragment.Length * 0.01f) * Size));

		const float Span = Progress - TailProgress;
		const FVector TailPosition = FMath::CubicInterp(Start, StartTangent, Target, EndTangent, TailProgress);
		const FVector TailTangent = FMath::CubicInterpDerivative(Start, StartTangent, Target, EndTangent, TailProgress);
		const double TrailWidth = Fragment.Width * 0.007 * Size;
		Trail->SetWorldLocation(TailPosition);
		Trail->SetStartScale(FVector2D(TrailWidth * 0.2f), false);
		Trail->SetEndScale(FVector2D(TrailWidth), false);
		Trail->SetStartAndEnd(FVector::ZeroVector, TailTangent * Span, HeadPosition - TailPosition, HeadTangent * Span);
	}
}

void UTBBloodAbsorptionComponent::ClearFlow()
{
	if (Fragments.IsEmpty()) return;
	for (const FFragment& Fragment : Fragments)
	{
		if (UStaticMeshComponent* Head = Fragment.Head.Get()) Head->DestroyComponent();
		if (USplineMeshComponent* Trail = Fragment.Trail.Get()) Trail->DestroyComponent();
	}
	Fragments.Reset();
	SetComponentTickIntervalAndCooldown(ProximityCheckInterval);
}

void UTBBloodAbsorptionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFlow();
	Super::EndPlay(EndPlayReason);
}
