#include "Components/TBPoolStateComponent.h"

#include "Components/TBOutlineComponent.h"
#include "Character/Human/TBCitizen.h"
#include "Character/Monster/TBMonster.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interface/TBPoolInterface.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

UTBPoolStateComponent::UTBPoolStateComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static const ConstructorHelpers::FObjectFinder<UNiagaraSystem> BoundaryEffect(TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/NS_PoolVolumeSparks.NS_PoolVolumeSparks"));
	DissolveBoundaryEffect = BoundaryEffect.Object;
	struct FMaterialPair { const TCHAR* Source; const TCHAR* Variant; };
	static const FMaterialPair Pairs[] = {
		{ TEXT("/Game/_Assets/_Original/Monster_Pack/Boris_monster/Material/Skin2/Mat_Boris_monster_Skin2_Body.Mat_Boris_monster_Skin2_Body"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/Mat_Boris_monster_Skin2_Body_Dissolve.Mat_Boris_monster_Skin2_Body_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Monster_Pack/Anasimus/Material/skin1/Mat_Anasimus_skin1_body.Mat_Anasimus_skin1_body"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/Mat_Anasimus_skin1_body_Dissolve.Mat_Anasimus_skin1_body_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Abyssal_Maw_Demon/material/MI_body_set_5_Inst.MI_body_set_5_Inst"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/MI_body_set_5_Inst_Dissolve.MI_body_set_5_Inst_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Monster_Pack/SpideEye/Material/Skin1/Mat_SpideEye_Skin1.Mat_SpideEye_Skin1"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/Mat_SpideEye_Skin1_Dissolve.Mat_SpideEye_Skin1_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Monster_Pack/SpideEye/Material/Skin1/Mat_SpideEye_Skin1_Eye_Gloss.Mat_SpideEye_Skin1_Eye_Gloss"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/Mat_SpideEye_Skin1_Eye_Gloss_Dissolve.Mat_SpideEye_Skin1_Eye_Gloss_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Victorian_People/Victorian_Poor_Men/Materials/M_Vic_poor_man_part1_v1.M_Vic_poor_man_part1_v1"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/M_Vic_poor_man_part1_v1_Dissolve.M_Vic_poor_man_part1_v1_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Victorian_People/Victorian_Poor_Men/Materials/M_Vic_poor_man_hair_brown.M_Vic_poor_man_hair_brown"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/M_Vic_poor_man_hair_brown_Dissolve.M_Vic_poor_man_hair_brown_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Victorian_People/Victorian_Poor_Men/Materials/M_Vic_poor_man_part2_v1.M_Vic_poor_man_part2_v1"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/M_Vic_poor_man_part2_v1_Dissolve.M_Vic_poor_man_part2_v1_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Gothic_Hunter_Vampire/material/set_1/MI_head_1_set_1_Inst.MI_head_1_set_1_Inst"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/MI_head_1_set_1_Inst_Dissolve.MI_head_1_set_1_Inst_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Gothic_Hunter_Vampire/material/set_1/MI_body_set_1_Inst.MI_body_set_1_Inst"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/MI_body_set_1_Inst_Dissolve.MI_body_set_1_Inst_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Gothic_Hunter_Vampire/material/set_1/MI_weapons_set_1_Inst.MI_weapons_set_1_Inst"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/MI_weapons_set_1_Inst_Dissolve.MI_weapons_set_1_Inst_Dissolve") },
		{ TEXT("/Game/_Assets/_Original/Gothic_Hunter_Vampire/material/set_1/MI_hair_set_1_Inst.MI_hair_set_1_Inst"), TEXT("/Game/_Assets/Particles/Desolve/PoolDissolveVolume/MI_hair_set_1_Inst_Dissolve.MI_hair_set_1_Inst_Dissolve") },
	};
	for (const FMaterialPair& Pair : Pairs)
	{
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Source(Pair.Source);
		ConstructorHelpers::FObjectFinder<UMaterialInterface> Variant(Pair.Variant);
		DissolveSources.Add(Source.Object);
		DissolveVariants.Add(Variant.Object);
	}
}

void UTBPoolStateComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTBPoolStateComponent, PoolState);
}

void UTBPoolStateComponent::SetPoolActive(bool bActive)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || (!bActive && !PoolState.bActive)) return;

	Owner->FlushNetDormancy();
	if (bActive && PoolState.bCorpseSettling) ResetDeathSettlement();
	PoolState.bActive = bActive;
	if (bActive) ++PoolState.Generation;
	ApplyPoolState();
	if (SupportsDissolve()) BeginDissolve(bActive);
	Owner->ForceNetUpdate();
}

void UTBPoolStateComponent::OnRep_PoolState(FTBPoolActivationState PreviousState)
{
	if (PoolState.bCorpseSettling != PreviousState.bCorpseSettling) ApplyDeathSettlement(PoolState.bCorpseSettling);
	ApplyPoolState();
	if (SupportsDissolve() && (PoolState.bActive != PreviousState.bActive || PoolState.Generation != PreviousState.Generation)) BeginDissolve(PoolState.bActive);
	AActor* Owner = GetOwner();
	if (PoolState.bActive && PoolState.Generation != PreviousState.Generation && IsValid(Owner)
		&& Owner->Implements<UTBPoolInterface>())
	{
		ITBPoolInterface::Execute_ClearHitImpactDecals(Owner);
	}
}

void UTBPoolStateComponent::StartDeathSettlement()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || !PoolState.bActive || PoolState.bCorpseSettling) return;
	GetWorld()->GetTimerManager().ClearTimer(DeathMontageTimer);
	WatchedDeathMontage = nullptr;
	Owner->FlushNetDormancy();
	PoolState.bCorpseSettling = true;
	ApplyDeathSettlement(true);
	Owner->ForceNetUpdate();
}

void UTBPoolStateComponent::WatchDeathMontage(UAnimMontage* Montage)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Montage || !GetWorld()) return;
	WatchedDeathMontage = Montage;
	GetWorld()->GetTimerManager().SetTimer(DeathMontageTimer, this, &ThisClass::CheckDeathMontage, 0.05f, true);
}

void UTBPoolStateComponent::CheckDeathMontage()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Character || !PoolState.bActive || PoolState.bCorpseSettling || !WatchedDeathMontage)
	{
		GetWorld()->GetTimerManager().ClearTimer(DeathMontageTimer);
		WatchedDeathMontage = nullptr;
		return;
	}
	if (Anim && Anim->Montage_IsPlaying(WatchedDeathMontage))
	{
		const float EndPosition = WatchedDeathMontage->GetPlayLength();
		const float HoldTime = WatchedDeathMontage->bEnableAutoBlendOut
			? FMath::Max(0.05f, WatchedDeathMontage->GetDefaultBlendOutTime()) : 0.05f;
		if (Anim->Montage_GetPosition(WatchedDeathMontage) < FMath::Max(0.f, EndPosition - HoldTime)) return;
		Anim->Montage_SetPosition(WatchedDeathMontage, FMath::Max(0.f, EndPosition - 0.01f));
		Anim->Montage_Pause(WatchedDeathMontage);
		Character->GetMesh()->TickAnimation(0.f, false);
		Character->GetMesh()->RefreshBoneTransforms();
	}
	UAnimMontage* Finished = WatchedDeathMontage;
	WatchedDeathMontage = nullptr;
	GetWorld()->GetTimerManager().ClearTimer(DeathMontageTimer);
	if (Anim && Anim->Montage_IsActive(Finished)) Anim->Montage_Pause(Finished);
	if (ATBCitizen* Citizen = Cast<ATBCitizen>(Character)) Citizen->OnDeathAnimationFinished();
	else if (ATBMonster* Monster = Cast<ATBMonster>(Character)) Monster->OnDeathAnimationFinished();
}

void UTBPoolStateComponent::ResetDeathSettlement()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || !PoolState.bCorpseSettling) return;
	PoolState.bCorpseSettling = false;
	ApplyDeathSettlement(false);
	Owner->ForceNetUpdate();
}

void UTBPoolStateComponent::ApplyDeathSettlement(bool bCorpseSettling)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh) return;
	if (bCorpseSettling)
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->bPauseAnims = true;
		if (UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
			Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		}
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->StopMovementImmediately();
			Movement->SetMovementMode(MOVE_Falling);
		}
	}
	else
	{
		Mesh->SetSimulatePhysics(false);
		const ACharacter* Defaults = Character->GetClass()->GetDefaultObject<ACharacter>();
		if (Character->GetCapsuleComponent()) Mesh->AttachToComponent(Character->GetCapsuleComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		if (Defaults && Defaults->GetMesh())
		{
			Mesh->bPauseAnims = Defaults->GetMesh()->bPauseAnims;
			Mesh->SetRelativeTransform(Defaults->GetMesh()->GetRelativeTransform());
			Mesh->SetCollisionProfileName(Defaults->GetMesh()->GetCollisionProfileName());
			Mesh->SetCollisionEnabled(Defaults->GetMesh()->GetCollisionEnabled());
			if (UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
			{
				const UCapsuleComponent* DefaultCapsule = Defaults->GetCapsuleComponent();
				Capsule->SetCollisionProfileName(DefaultCapsule->GetCollisionProfileName());
				Capsule->SetCollisionResponseToChannels(DefaultCapsule->GetCollisionResponseToChannels());
				Capsule->SetCollisionEnabled(DefaultCapsule->GetCollisionEnabled());
			}
		}
	}
}

void UTBPoolStateComponent::ApplyPoolState()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return;
	if (UTBOutlineComponent* Outline = Owner->FindComponentByClass<UTBOutlineComponent>())
	{
		Outline->ClearOutlineReveals();
	}
	ACharacter* Character = Cast<ACharacter>(Owner);
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;

	if (!PoolState.bActive)
	{
		if (!bAppliedInactive)
		{
			bRestoreCollision = Owner->GetActorEnableCollision();
			bRestoreActorTick = Owner->IsActorTickEnabled();
			bRestoreMovementTick = Movement && Movement->IsComponentTickEnabled();
			bRestoreMeshTick = Mesh && Mesh->IsComponentTickEnabled();
			bAppliedInactive = true;
		}
		if (!SupportsDissolve()) Owner->SetActorHiddenInGame(true);
		Owner->SetActorTickEnabled(false);
		if (Movement) Movement->SetComponentTickEnabled(false);
		if (Mesh) Mesh->SetComponentTickEnabled(false);
		Owner->SetActorEnableCollision(false);
	}
	else if (bAppliedInactive)
	{
		bAppliedInactive = false;
		Owner->SetActorHiddenInGame(false);
		Owner->SetActorTickEnabled(bRestoreActorTick);
		if (Movement) Movement->SetComponentTickEnabled(bRestoreMovementTick);
		if (Mesh) Mesh->SetComponentTickEnabled(bRestoreMeshTick);
		Owner->SetActorEnableCollision(bRestoreCollision);
	}
}

bool UTBPoolStateComponent::SupportsDissolve() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || (!Cast<ATBCitizen>(Character) && !Cast<ATBMonster>(Character)) || !Character->GetMesh()) return false;
	const USkeletalMeshComponent* Mesh = Character->GetMesh();
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Material = Mesh->GetMaterial(Slot);
		if (ActiveDissolveMaterials.IsValidIndex(Slot) && ActiveDissolveMaterials[Slot] == Material && OriginalMaterials.IsValidIndex(Slot)) Material = OriginalMaterials[Slot];
		const int32 Index = DissolveSources.IndexOfByKey(Material);
		if (Index == INDEX_NONE || !DissolveVariants.IsValidIndex(Index) || !DissolveVariants[Index]) return false;
	}
	return Mesh->GetNumMaterials() > 0;
}

void UTBPoolStateComponent::BeginDissolve(bool bAppearing)
{
	FinishDissolve();
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	DissolveMesh = Character ? Character->GetMesh() : nullptr;
	if (!DissolveMesh) return;
	DissolveElapsed = 0.f;
	NextBoundarySparkTime = 0.f;
	BoundarySampleIndex = 0;
	bDissolveAppearing = bAppearing;
	for (int32 Slot = 0; Slot < DissolveMesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Original = DissolveMesh->GetMaterial(Slot);
		OriginalMaterials.Add(Original);
		OriginalMaterialOverrides.Add(DissolveMesh->OverrideMaterials.IsValidIndex(Slot) ? DissolveMesh->OverrideMaterials[Slot].Get() : nullptr);
		const int32 Index = DissolveSources.IndexOfByKey(Original);
		UMaterialInstanceDynamic* MID = Index != INDEX_NONE ? UMaterialInstanceDynamic::Create(DissolveVariants[Index], this) : nullptr;
		ActiveDissolveMaterials.Add(MID);
		if (MID) DissolveMesh->SetMaterial(Slot, MID);
	}
	UpdateDissolveMaterials();
	SetComponentTickEnabled(true);
}

void UTBPoolStateComponent::UpdateDissolveMaterials()
{
	const float Alpha = FMath::Clamp(DissolveElapsed / FMath::Max(PoolState.DissolveDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const float Threshold = FMath::Lerp(-1.f, 2.f, bDissolveAppearing ? 1.f - Alpha : Alpha);
	for (UMaterialInstanceDynamic* MID : ActiveDissolveMaterials) if (MID) MID->SetScalarParameterValue(TEXT("PoolDissolve"), Threshold);
}

void UTBPoolStateComponent::SpawnDissolveBoundarySparks(float Progress)
{
	if (!DissolveMesh || !DissolveBoundaryEffect || GetNetMode() == NM_DedicatedServer) return;
	const FBoxSphereBounds Bounds = DissolveMesh->Bounds;
	const float Radius = Bounds.SphereRadius * FMath::Clamp(Progress * 1.2f, 0.f, 1.2f);
	if (Radius < 5.f) return;
	for (int32 Attempt = 0; Attempt < 16; ++Attempt)
	{
		const int32 Index = BoundarySampleIndex++;
		const float Z = 1.f - 2.f * (static_cast<float>(Index % 16) + 0.5f) / 16.f;
		const float Angle = static_cast<float>(Index) * 2.39996323f;
		const float XY = FMath::Sqrt(FMath::Max(0.f, 1.f - Z * Z));
		const FVector Offset = FVector(FMath::Cos(Angle) * XY, FMath::Sin(Angle) * XY, Z) * Radius;
		if (FMath::Abs(Offset.X) > Bounds.BoxExtent.X || FMath::Abs(Offset.Y) > Bounds.BoxExtent.Y || FMath::Abs(Offset.Z) > Bounds.BoxExtent.Z) continue;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DissolveBoundaryEffect, Bounds.Origin + Offset,
			FRotator::ZeroRotator, FVector(0.15f), true, true, ENCPoolMethod::AutoRelease);
		break;
	}
}

void UTBPoolStateComponent::FinishDissolve()
{
	if (DissolveMesh)
	{
		for (int32 Slot = 0; Slot < OriginalMaterials.Num(); ++Slot)
		{
			if (ActiveDissolveMaterials.IsValidIndex(Slot) && ActiveDissolveMaterials[Slot]
				&& DissolveMesh->GetMaterial(Slot) == ActiveDissolveMaterials[Slot]) DissolveMesh->SetMaterial(Slot, OriginalMaterialOverrides[Slot]);
		}
	}
	OriginalMaterials.Reset();
	OriginalMaterialOverrides.Reset();
	ActiveDissolveMaterials.Reset();
	DissolveMesh = nullptr;
	SetComponentTickEnabled(false);
}

void UTBPoolStateComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	DissolveElapsed += DeltaTime;
	UpdateDissolveMaterials();
	if (DissolveElapsed >= NextBoundarySparkTime)
	{
		const float Alpha = FMath::Clamp(DissolveElapsed / FMath::Max(PoolState.DissolveDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
		SpawnDissolveBoundarySparks(bDissolveAppearing ? 1.f - Alpha : Alpha);
		NextBoundarySparkTime = DissolveElapsed + 0.2f;
	}
	if (DissolveElapsed >= PoolState.DissolveDuration)
	{
		if (!bDissolveAppearing && GetOwner()) GetOwner()->SetActorHiddenInGame(true);
		FinishDissolve();
	}
}
