#include "Components/TBAttackAfterimageComponent.h"

#include "Camera/CameraComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 MaxAfterimageSnapshots = 8;
	constexpr float MinAfterimageDistance = 30.0f;
	const FName OpacityParameter(TEXT("Opacity"));

	// 실제 자기 1인칭 화면에서만 사용할 카메라 전방 방향
	bool TryGetFirstPersonViewDirection(AActor* Owner, FVector& OutDirection)
	{
		const ATBPlayer* Player = Cast<ATBPlayer>(Owner);
		const APlayerController* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
		const USkeletalMeshComponent* FirstPersonMesh = Player ? Player->GetFirstPersonMesh() : nullptr;
		const UCameraComponent* Camera = FirstPersonMesh ? Cast<UCameraComponent>(FirstPersonMesh->GetAttachParent()) : nullptr;
		if (!Player || !Player->IsLocallyControlled() || !Controller || !Controller->IsLocalController()
			|| Controller->GetViewTarget() != Player || !IsValid(FirstPersonMesh) || FirstPersonMesh->bOwnerNoSee
			|| FirstPersonMesh->bHiddenInGame || !FirstPersonMesh->IsVisible() || !IsValid(Camera) || !Camera->IsActive())
		{
			return false;
		}
		OutDirection = Camera->GetForwardVector();
		return !OutDirection.ContainsNaN() && !OutDirection.IsNearlyZero();
	}
}

UTBAttackAfterimageComponent::UTBAttackAfterimageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bTickInEditor = true;
	SetIsReplicatedByDefault(false);
}

bool UTBAttackAfterimageComponent::Start(USkeletalMeshComponent* InSourceMesh, UMaterialInterface* InMaterial, float InEmissionDuration, float InSnapshotLifetime, float InSnapshotInterval, float InOpacity, float InFirstPersonForwardOffset)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || Owner->GetNetMode() == NM_DedicatedServer
		|| !IsValid(InSourceMesh) || !IsValid(InSourceMesh->GetSkeletalMeshAsset()) || !IsValid(InMaterial)
		|| !FMath::IsFinite(InEmissionDuration) || InEmissionDuration <= 0.0f
		|| !FMath::IsFinite(InSnapshotLifetime) || InSnapshotLifetime <= 0.0f
		|| !FMath::IsFinite(InSnapshotInterval) || InSnapshotInterval <= 0.0f
		|| !FMath::IsFinite(InOpacity) || InOpacity <= 0.0f
		|| !FMath::IsFinite(InFirstPersonForwardOffset) || InFirstPersonForwardOffset < 0.0f)
	{
		return false;
	}

	if (!IsRegistered())
	{
		RegisterComponent();
		if (!IsRegistered())
		{
			return false;
		}
	}

	StopEmission();
	ClearSnapshots();
	SourceMesh = InSourceMesh;
	SnapshotMaterial = InMaterial;
	EmissionDuration = InEmissionDuration;
	EmissionAge = 0.0f;
	SnapshotLifetime = InSnapshotLifetime;
	SnapshotInterval = InSnapshotInterval;
	InitialOpacity = FMath::Clamp(InOpacity, 0.0f, 1.0f);
	FirstPersonForwardOffset = InFirstPersonForwardOffset;
	TimeSinceSnapshot = 0.0f;
	bHasSnapshotLocation = false;
	bEmitting = true;

	// 애니메이션 갱신 이후의 자세를 복사하도록 원본 메시 틱에 종속
	AddTickPrerequisiteComponent(InSourceMesh);
	SetComponentTickEnabled(true);
	SpawnSnapshot();
	return true;
}

void UTBAttackAfterimageComponent::StopEmission()
{
	bEmitting = false;
	if (USkeletalMeshComponent* Mesh = SourceMesh.Get())
	{
		RemoveTickPrerequisiteComponent(Mesh);
	}
	SourceMesh.Reset();
}

void UTBAttackAfterimageComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}

	for (int32 Index = Snapshots.Num() - 1; Index >= 0; --Index)
	{
		FTBAttackAfterimageSnapshot& Snapshot = Snapshots[Index];
		Snapshot.Age += DeltaTime;
		if (!IsValid(Snapshot.Mesh) || !IsValid(Snapshot.Material) || Snapshot.Age >= SnapshotLifetime)
		{
			if (IsValid(Snapshot.Mesh))
			{
				Snapshot.Mesh->DestroyComponent();
			}
			Snapshots.RemoveAtSwap(Index);
			continue;
		}

		// 시작과 끝의 급격한 투명도 변화를 줄이는 부드러운 감쇠
		const float Alpha = FMath::Clamp(Snapshot.Age / SnapshotLifetime, 0.0f, 1.0f);
		const float Fade = 1.0f - Alpha * Alpha * (3.0f - 2.0f * Alpha);
		Snapshot.Material->SetScalarParameterValue(OpacityParameter, InitialOpacity * Fade);
	}

	if (bEmitting)
	{
		EmissionAge += DeltaTime;
		TimeSinceSnapshot += DeltaTime;
		USkeletalMeshComponent* Mesh = SourceMesh.Get();
		if (!IsValid(Mesh) || !IsValid(Mesh->GetSkeletalMeshAsset()) || EmissionAge >= EmissionDuration)
		{
			StopEmission();
		}
		else if (TimeSinceSnapshot >= SnapshotInterval && Snapshots.Num() < MaxAfterimageSnapshots
			&& (!bHasSnapshotLocation || FVector::DistSquared(Mesh->GetComponentLocation(), LastSnapshotLocation) >= FMath::Square(MinAfterimageDistance)))
		{
			// 낮은 프레임에서도 같은 위치에 여러 장을 쌓지 않고 현재 자세 한 장만 생성
			if (SpawnSnapshot())
			{
				TimeSinceSnapshot = 0.0f;
			}
		}
	}

	if (!bEmitting && Snapshots.IsEmpty())
	{
		DestroyComponent();
	}
}

bool UTBAttackAfterimageComponent::SpawnSnapshot()
{
	USkeletalMeshComponent* Mesh = SourceMesh.Get();
	AActor* Owner = GetOwner();
	if (!IsValid(Mesh) || !IsValid(Owner) || !IsValid(SnapshotMaterial)
		|| !IsValid(Mesh->GetSkeletalMeshAsset()) || Mesh->GetBoneSpaceTransforms().IsEmpty()
		|| Snapshots.Num() >= MaxAfterimageSnapshots)
	{
		return false;
	}

	UPoseableMeshComponent* Afterimage = NewObject<UPoseableMeshComponent>(Owner, NAME_None, RF_Transient);
	Afterimage->SetSkinnedAssetAndUpdate(Mesh->GetSkeletalMeshAsset());
	Afterimage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Afterimage->SetGenerateOverlapEvents(false);
	Afterimage->SetCanEverAffectNavigation(false);
	Afterimage->SetCastShadow(false);
	Afterimage->SetReceivesDecals(false);
	Afterimage->SetRenderCustomDepth(false);
	Afterimage->SetOwnerNoSee(false);
	Afterimage->SetOnlyOwnerSee(false);
	Afterimage->SetAbsolute(true, true, true);
	FTransform SnapshotTransform = Mesh->GetComponentTransform();
	FVector ViewDirection;
	if (FirstPersonForwardOffset > 0.0f && TryGetFirstPersonViewDirection(Owner, ViewDirection))
	{
		// 생성 시 한 번만 전방 이동한 뒤 해당 월드 위치에 자세 고정
		SnapshotTransform.AddToTranslation(ViewDirection * FirstPersonForwardOffset);
	}
	Afterimage->SetWorldTransform(SnapshotTransform);
	Afterimage->RegisterComponent();
	if (!Afterimage->IsRegistered())
	{
		Afterimage->DestroyComponent();
		return false;
	}

	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(SnapshotMaterial, Afterimage);
	if (!Material)
	{
		Afterimage->DestroyComponent();
		return false;
	}
	Material->SetScalarParameterValue(OpacityParameter, InitialOpacity);
	for (int32 Index = 0; Index < Afterimage->GetNumMaterials(); ++Index)
	{
		Afterimage->SetMaterial(Index, Material);
	}

	// 원본과 동일한 크기·자세를 저장한 뒤 이후 애니메이션과 이동에서 분리
	Afterimage->CopyPoseFromSkeletalComponent(Mesh);
	Afterimage->RefreshBoneTransforms();
	Afterimage->SetComponentTickEnabled(false);

	FTBAttackAfterimageSnapshot& Snapshot = Snapshots.AddDefaulted_GetRef();
	Snapshot.Mesh = Afterimage;
	Snapshot.Material = Material;
	LastSnapshotLocation = Mesh->GetComponentLocation();
	bHasSnapshotLocation = true;
	return true;
}

void UTBAttackAfterimageComponent::ClearSnapshots()
{
	for (FTBAttackAfterimageSnapshot& Snapshot : Snapshots)
	{
		if (IsValid(Snapshot.Mesh))
		{
			Snapshot.Mesh->DestroyComponent();
		}
	}
	Snapshots.Reset();
}

void UTBAttackAfterimageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopEmission();
	ClearSnapshots();
	Super::EndPlay(EndPlayReason);
}

void UTBAttackAfterimageComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	StopEmission();
	ClearSnapshots();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
