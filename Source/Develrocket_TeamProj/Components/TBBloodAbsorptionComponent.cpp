#include "Components/TBBloodAbsorptionComponent.h"

#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr int32 PointsPerFragment = 10;
	constexpr int32 MaxFragmentsPerFlow = 32;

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
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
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

	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultAbsorbSound(
		TEXT("/Game/_Game/Audio/SFX/Skill/yodguard-potion-drink-3-540167.yodguard-potion-drink-3-540167"));
	AbsorbSound = DefaultAbsorbSound.Object;
}

void UTBBloodAbsorptionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const FVector Target = GetComponentTransform().TransformPositionNoScale(TargetOffset);
	for (int32 Index = ActiveFlows.Num() - 1; Index >= 0; --Index)
	{
		FFlow& Flow = ActiveFlows[Index];
		Flow.Age += DeltaTime;
		if (Flow.Age >= Flow.Duration)
		{
			ClearFlow(Flow);
			ActiveFlows.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		UpdateFlow(Flow, Target);
	}

	if (ActiveFlows.IsEmpty()) SetComponentTickEnabled(false);
}

void UTBBloodAbsorptionComponent::PlayScoreAbsorption(const FVector& Source, int32 AwardedScore)
{
	const UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (AwardedScore <= 0 || !Owner || !IsRegistered() || !World || !World->IsGameWorld()
		|| World->GetNetMode() == NM_DedicatedServer || !FragmentMesh || !TrailMesh || !FragmentMaterial || !TrailMaterial)
	{
		return;
	}

	// 흡수 연출은 본인 화면 전용이라 소리도 2D
	UGameplayStatics::PlaySound2D(this, AbsorbSound);

	const FVector Target = GetComponentTransform().TransformPositionNoScale(TargetOffset);
	const FVector Direction = Target - Source;

	UMaterialInstanceDynamic* HeadMaterial = UMaterialInstanceDynamic::Create(FragmentMaterial, this);
	HeadMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(3.2f, 0.075f, 0.045f));
	UMaterialInstanceDynamic* TailMaterial = UMaterialInstanceDynamic::Create(TrailMaterial, this);
	TailMaterial->SetVectorParameterValue(TEXT("LaserColor"), FLinearColor(0.58f, 0.012f, 0.025f));

	FRandomStream Random(static_cast<int32>(GetTypeHash(FGuid::NewGuid())));
	FVector Side, Up;
	Direction.GetSafeNormal(UE_SMALL_NUMBER, GetForwardVector()).FindBestAxisVectors(Side, Up);
	const float Duration = FMath::Max(FlowDuration, 0.1f);
	const int32 FragmentCount = FMath::Clamp(FMath::RoundToInt(AwardedScore / static_cast<double>(PointsPerFragment)), 1, MaxFragmentsPerFlow);
	const double Spread = FMath::Min<double>(CurveSpread, Direction.Size() * 0.62);
	const double StartAngle = Random.FRandRange(0.0f, 2.0f * PI);
	FFlow& Flow = ActiveFlows.Add_GetRef({Source, {}, Duration});
	Flow.Fragments.Reserve(FragmentCount);
	for (int32 Index = 0; Index < FragmentCount; ++Index)
	{
		const double Angle = StartAngle + Index * 2.399963 + Random.FRandRange(-0.4f, 0.4f);
		const double Twist = Angle + Random.FRandRange(-2.5f, 2.5f);
		const FVector LaunchSide = Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
		const FVector ArrivalSide = Side * FMath::Cos(Twist) + Up * FMath::Sin(Twist);
		const float TravelTime = Duration * Random.FRandRange(0.44f, 0.68f);
		const float LaunchWindow = Duration - TravelTime;
		const float LaunchFraction = (Index + Random.FRandRange(0.0f, 0.85f)) / FragmentCount;

		UStaticMeshComponent* Head = NewObject<UStaticMeshComponent>(Owner,
			MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), TEXT("BloodFragmentHead")), RF_Transient);
		ConfigureFragmentMesh(*Head, FragmentMesh, HeadMaterial);
		Head->RegisterComponent();

		USplineMeshComponent* Trail = NewObject<USplineMeshComponent>(Owner,
			MakeUniqueObjectName(Owner, USplineMeshComponent::StaticClass(), TEXT("BloodFragmentTrail")), RF_Transient);
		ConfigureFragmentMesh(*Trail, TrailMesh, TailMaterial);
		Trail->SetForwardAxis(ESplineMeshAxis::Z, false);
		Trail->RegisterComponent();

		Flow.Fragments.Add({Head, Trail, LaunchSide * Random.FRandRange(4.0f, 15.0f),
			LaunchSide * (Spread * Random.FRandRange(0.60f, 1.32f)),
			ArrivalSide * (Spread * Random.FRandRange(0.32f, 0.95f)),
			LaunchFraction * LaunchWindow, TravelTime, Random.FRandRange(6.0f, 15.0f), Random.FRandRange(1.8f, 4.6f)});
	}

	SetComponentTickIntervalAndCooldown(0.0f);
	SetComponentTickEnabled(true);
}

void UTBBloodAbsorptionComponent::UpdateFlow(const FFlow& Flow, const FVector& Target)
{
	for (const FFragment& Fragment : Flow.Fragments)
	{
		UStaticMeshComponent* Head = Fragment.Head.Get();
		USplineMeshComponent* Trail = Fragment.Trail.Get();
		if (!Head || !Trail) continue;

		const float Life = (Flow.Age - Fragment.Delay) / Fragment.TravelTime;
		const bool bFragmentVisible = Life > 0.0f && Life < 1.0f;
		Head->SetHiddenInGame(!bFragmentVisible);
		Trail->SetHiddenInGame(!bFragmentVisible);
		if (!bFragmentVisible) continue;

		const FVector Start = Flow.Source + Fragment.LaunchOffset;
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

void UTBBloodAbsorptionComponent::ClearFlow(const FFlow& Flow)
{
	for (const FFragment& Fragment : Flow.Fragments)
	{
		if (UStaticMeshComponent* Head = Fragment.Head.Get()) Head->DestroyComponent();
		if (USplineMeshComponent* Trail = Fragment.Trail.Get()) Trail->DestroyComponent();
	}
}

void UTBBloodAbsorptionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const FFlow& Flow : ActiveFlows)
	{
		ClearFlow(Flow);
	}
	ActiveFlows.Reset();
	Super::EndPlay(EndPlayReason);
}
