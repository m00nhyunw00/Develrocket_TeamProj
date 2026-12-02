#include "AbilitySystem/GameplayCues/TBGameplayCue_AttackVisual.h"

#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBAttackAfterimageComponent.h"
#include "Components/TBAttackMovementTrailComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceSkeletalMesh.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "Serialization/CustomVersion.h"

DEFINE_LOG_CATEGORY_STATIC(LogTBAttackVisual, Log, All);

namespace
{
	const FName EmittingVisualTag(TEXT("TB.AttackVisual.Emitting"));
	const FGuid AttackVisualSettingsVersionGuid(0xB3EEA816, 0x99D54CDF, 0xB36240E1, 0x725B8534);
	constexpr int32 GroupedSettingsVersion = 1;
	FCustomVersionRegistration AttackVisualSettingsVersionRegistration(AttackVisualSettingsVersionGuid, GroupedSettingsVersion, TEXT("TBAttackVisualSettings"));

	ATBPlayer* ResolveVisualPlayer(AActor* MyTarget, const FGameplayCueParameters& Parameters)
	{
		ATBPlayer* Player = Cast<ATBPlayer>(Parameters.EffectCauser.Get());
		return IsValid(Player) ? Player : Cast<ATBPlayer>(MyTarget);
	}
}

FTBAttackAttachedVisualSettings* FTBAttackVisualSettings::GetAttachmentSettings()
{
	if (VisualType == ETBAttackVisualType::Firearm)
	{
		return &Firearm.WeaponEffect;
	}
	if (VisualType == ETBAttackVisualType::MovementTrail)
	{
		return &MovementTrail.Attachment;
	}
	return VisualType == ETBAttackVisualType::BladeTrail ? &BladeTrail.Attachment : nullptr;
}

const FTBAttackAttachedVisualSettings* FTBAttackVisualSettings::GetAttachmentSettings() const
{
	if (VisualType == ETBAttackVisualType::Firearm)
	{
		return &Firearm.WeaponEffect;
	}
	if (VisualType == ETBAttackVisualType::MovementTrail)
	{
		return &MovementTrail.Attachment;
	}
	return VisualType == ETBAttackVisualType::BladeTrail ? &BladeTrail.Attachment : nullptr;
}

bool FTBAttackVisualSettings::Serialize(FArchive& Ar)
{
	Ar.UsingCustomVersion(AttackVisualSettingsVersionGuid);
	return false;
}

bool FTBAttackVisualSettings::ShouldMigrateLegacySettings(const FArchive& Ar)
{
	// BP 재컴파일·복제·Undo의 메모리 직렬화에서 현재 설정을 덮어쓰지 않음
	return Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting()
		&& Ar.CustomVer(AttackVisualSettingsVersionGuid) < GroupedSettingsVersion;
}

void FTBAttackVisualSettings::PostSerialize(const FArchive& Ar)
{
	if (!ShouldMigrateLegacySettings(Ar))
	{
		return;
	}

	FTBAttackAttachedVisualSettings Attachment;
	Attachment.NormalSystem = NormalSystem_DEPRECATED;
	Attachment.SocketName = SocketName_DEPRECATED;
	Attachment.LocationOffset = LocationOffset_DEPRECATED;
	Attachment.RotationOffset = RotationOffset_DEPRECATED;
	Attachment.EffectScale = EffectScale_DEPRECATED;
	Attachment.bAttachToCharacterRoot = bAttachToCharacterRoot_DEPRECATED;
	Attachment.TrailFadeOutDuration = TrailFadeOutDuration_DEPRECATED;
	Firearm.WeaponEffect = Attachment;
	BladeTrail.Attachment = Attachment;

	Firearm.TrailSystem = TrailSystem_DEPRECATED;
	Firearm.MuzzleImpactSystem = MuzzleImpactSystem_DEPRECATED;
	Firearm.MuzzleImpactScale = MuzzleImpactScale_DEPRECATED;
	Firearm.MuzzleImpactDuration = MuzzleImpactDuration_DEPRECATED;
	Firearm.FirstPersonMuzzleImpactDuration = FirstPersonMuzzleImpactDuration_DEPRECATED;
	Firearm.MuzzleSocketName = MuzzleSocketName_DEPRECATED;
	BladeTrail.TrailEndSocketName = TrailEndSocketName_DEPRECATED;
	BladeTrail.TrailSegments = TrailSegments_DEPRECATED;
	BladeTrail.TrailMeshParameterName = TrailMeshParameterName_DEPRECATED;
	BodyAfterimage.Material = AfterimageMaterial_DEPRECATED;
	BodyAfterimage.SnapshotLifetime = SnapshotLifetime_DEPRECATED;
	BodyAfterimage.SnapshotInterval = SnapshotInterval_DEPRECATED;
	BodyAfterimage.Opacity = AfterimageOpacity_DEPRECATED;

	// 기존 재생 우선순위를 유지하면서 해당 종류만 편집 화면에 표시
	if (AfterimageMaterial_DEPRECATED != nullptr)
	{
		VisualType = ETBAttackVisualType::BodyAfterimage;
	}
	else if (TrailSystem_DEPRECATED != nullptr || MuzzleImpactSystem_DEPRECATED != nullptr)
	{
		VisualType = ETBAttackVisualType::Firearm;
	}
	else if (!TrailSegments_DEPRECATED.IsEmpty() || !TrailEndSocketName_DEPRECATED.IsNone())
	{
		VisualType = ETBAttackVisualType::BladeTrail;
	}
	else
	{
		// 단일 소켓 부착 연출도 총격의 WeaponEffect에서 재생 가능
		VisualType = ETBAttackVisualType::Firearm;
	}
}

bool UTBGameplayCue_AttackVisual::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	// ASC의 Owner가 PlayerState일 수 있으므로 EffectCauser 사용
	ATBPlayer* Player = ResolveVisualPlayer(MyTarget, Parameters);

	if (!IsValid(Player) || Player->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	UWorld* World = Player->GetWorld();
	const bool bFirstPerson = Player->IsLocallyControlled();
	USkeletalMeshComponent* Mesh = bFirstPerson ? Player->GetFirstPersonMesh() : Player->GetMesh();

	if (!World)
	{
		return false;
	}

	// 자식 Cue가 선택한 설정을 공통 재생 경로에 전달
	FTBAttackVisualSettings Settings;
	if (!ResolveSettings(Parameters, Settings))
	{
		UE_LOG(LogTBAttackVisual, Warning,
			TEXT("%s: No attack visual settings for cue %s."),
			*GetName(), *Parameters.OriginalTag.ToString());
		return false;
	}

	if (Settings.VisualType == ETBAttackVisualType::BodyAfterimage)
	{
		return SpawnBodyAfterimage(Player, Settings);
	}
	// 지속 이동 효과는 GE의 시작·제거 이벤트로만 수명 관리
	if (Settings.VisualType == ETBAttackVisualType::MovementTrail)
	{
		return false;
	}
	if (!IsValid(Mesh))
	{
		return false;
	}

	const FTBAttackAttachedVisualSettings* Attachment = Settings.GetAttachmentSettings();
	if (!Attachment)
	{
		return false;
	}
	USceneComponent* AttachComponent = Attachment->bAttachToCharacterRoot ? Player->GetRootComponent() : Mesh;
	const bool bAttachedSpawned = SpawnAttachedVisual(World, AttachComponent, Settings);
	const bool bBeamSpawned = SpawnBeam(World, Mesh, Parameters.Location, bFirstPerson, Settings);
	const bool bMuzzleSpawned = SpawnMuzzle(World, Mesh, bFirstPerson, Settings);

	return bAttachedSpawned || bBeamSpawned || bMuzzleSpawned;
}

bool UTBGameplayCue_AttackVisual::OnActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	ATBPlayer* Player = ResolveVisualPlayer(MyTarget, Parameters);
	FTBAttackVisualSettings Settings;
	if (!IsValid(Player) || Player->GetNetMode() == NM_DedicatedServer || !ResolveSettings(Parameters, Settings))
	{
		return false;
	}

	// Static Cue의 공유 CDO 대신 대상 캐릭터의 컴포넌트에 실행 식별자 보관
	const FName ActiveCueTag = Parameters.OriginalTag.GetTagName();
	if (Settings.VisualType == ETBAttackVisualType::MovementTrail)
	{
		return SpawnMovementTrail(Player, Settings, ActiveCueTag);
	}
	TInlineComponentArray<UTBAttackAfterimageComponent*> Afterimages(Player);
	for (UTBAttackAfterimageComponent* Component : Afterimages)
	{
		if (IsValid(Component) && Component->ComponentHasTag(ActiveCueTag) && Component->IsEmitting())
		{
			return true;
		}
	}

	TInlineComponentArray<UNiagaraComponent*> Components(Player);
	for (UNiagaraComponent* Component : Components)
	{
		if (IsValid(Component) && Component->ComponentHasTag(ActiveCueTag) && Component->ComponentHasTag(EmittingVisualTag))
		{
			return true;
		}
	}

	if (Settings.VisualType == ETBAttackVisualType::BodyAfterimage)
	{
		return SpawnBodyAfterimage(Player, Settings, ActiveCueTag);
	}

	const FTBAttackAttachedVisualSettings* Attachment = Settings.GetAttachmentSettings();
	if (!Attachment)
	{
		return false;
	}
	USceneComponent* AttachComponent = Attachment->bAttachToCharacterRoot ? Player->GetRootComponent()
		: (Player->IsLocallyControlled() ? Player->GetFirstPersonMesh() : Player->GetMesh());
	return SpawnAttachedVisual(Player->GetWorld(), AttachComponent, Settings, ActiveCueTag);
}

bool UTBGameplayCue_AttackVisual::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	FTBAttackVisualSettings Settings;
	if (!ResolveSettings(Parameters, Settings) || Settings.VisualType != ETBAttackVisualType::MovementTrail)
	{
		return false;
	}

	// OnActive와 함께 수신돼도 이미 방출 중인 컴포넌트 재사용
	return OnActive_Implementation(MyTarget, Parameters);
}

bool UTBGameplayCue_AttackVisual::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	ATBPlayer* Player = ResolveVisualPlayer(MyTarget, Parameters);
	FTBAttackVisualSettings Settings;
	if (!IsValid(Player) || Player->GetNetMode() == NM_DedicatedServer || !ResolveSettings(Parameters, Settings))
	{
		return false;
	}

	const FName ActiveCueTag = Parameters.OriginalTag.GetTagName();
	if (Settings.VisualType == ETBAttackVisualType::MovementTrail)
	{
		TInlineComponentArray<UTBAttackMovementTrailComponent*> Trails(Player);
		for (UTBAttackMovementTrailComponent* Trail : Trails)
		{
			if (IsValid(Trail) && Trail->ComponentHasTag(ActiveCueTag))
			{
				Trail->StopEmission();
			}
		}
		return true;
	}
	TInlineComponentArray<UTBAttackAfterimageComponent*> Afterimages(Player);
	for (UTBAttackAfterimageComponent* Component : Afterimages)
	{
		if (IsValid(Component) && Component->ComponentHasTag(ActiveCueTag))
		{
			Component->StopEmission();
		}
	}

	const FTBAttackAttachedVisualSettings* Attachment = Settings.GetAttachmentSettings();
	TInlineComponentArray<UNiagaraComponent*> Components(Player);
	for (UNiagaraComponent* Component : Components)
	{
		if (Attachment && IsValid(Component) && Component->ComponentHasTag(ActiveCueTag))
		{
			if (Settings.VisualType == ETBAttackVisualType::BladeTrail)
			{
				// 어빌리티 종료 시 잔여 입자의 소켓 추적까지 제거하여 다음 공격으로 이어지는 트레일 방지
				// 이미 타이머로 방출을 멈춘 컴포넌트도 함께 정리
				Component->DestroyComponent();
			}
			else
			{
				StopAttachedVisual(Component, Attachment->TrailFadeOutDuration, Attachment->bAttachToCharacterRoot);
			}
		}
	}
	return true;
}

bool UTBGameplayCue_AttackVisual::ResolveSettings(const FGameplayCueParameters& Parameters, FTBAttackVisualSettings& OutSettings) const
{
	const FTBAttackVisualSettings* Settings = AttackVisuals.FindByPredicate(
		[&Parameters](const FTBAttackVisualSettings& Candidate)
		{
			return Candidate.CueTag.IsValid() && Candidate.CueTag == Parameters.OriginalTag;
		});
	if (!Settings)
	{
		return false;
	}

	OutSettings = *Settings;
	return true;
}

bool UTBGameplayCue_AttackVisual::SpawnMovementTrail(ATBPlayer* Player, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	if (!IsValid(Player) || !Player->GetWorld() || ActiveCueTag.IsNone())
	{
		return false;
	}

	TInlineComponentArray<UTBAttackMovementTrailComponent*> Trails(Player);
	for (UTBAttackMovementTrailComponent* Trail : Trails)
	{
		if (IsValid(Trail) && Trail->ComponentHasTag(ActiveCueTag) && Trail->IsEmitting())
		{
			return true;
		}
	}

	UTBAttackMovementTrailComponent* Trail = NewObject<UTBAttackMovementTrailComponent>(Player, NAME_None, RF_Transient);
	if (!IsValid(Trail))
	{
		return false;
	}
	Trail->ComponentTags.Add(ActiveCueTag);
	Trail->RegisterComponent();
	if (!Trail->Start(Player, Settings.MovementTrail))
	{
		Trail->DestroyComponent();
		return false;
	}
	return true;
}

bool UTBGameplayCue_AttackVisual::SpawnBodyAfterimage(ATBPlayer* Player, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	if (!IsValid(Player) || !Player->GetWorld() || !IsValid(Player->GetMesh()) || !IsValid(Settings.BodyAfterimage.Material.Get()))
	{
		return false;
	}

	UTBAttackAfterimageComponent* Afterimage = NewObject<UTBAttackAfterimageComponent>(Player);
	if (!IsValid(Afterimage))
	{
		return false;
	}
	if (!ActiveCueTag.IsNone())
	{
		Afterimage->ComponentTags.Add(ActiveCueTag);
	}
	Afterimage->RegisterComponent();
	if (!Afterimage->Start(Player->GetMesh(), Settings.BodyAfterimage.Material.Get(), Settings.EffectDuration, Settings.BodyAfterimage.SnapshotLifetime, Settings.BodyAfterimage.SnapshotInterval, Settings.BodyAfterimage.Opacity, Settings.BodyAfterimage.FirstPersonForwardOffset))
	{
		Afterimage->DestroyComponent();
		return false;
	}
	return true;
}

bool UTBGameplayCue_AttackVisual::SpawnAttachedVisual(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	const FTBAttackAttachedVisualSettings* Attachment = Settings.GetAttachmentSettings();
	if (!Attachment)
	{
		return false;
	}

	// 총 부착 연출과 루트 부착은 한 번만 재생, 검은 소켓 쌍별 재생
	if (Settings.VisualType != ETBAttackVisualType::BladeTrail || Attachment->bAttachToCharacterRoot || Settings.BladeTrail.TrailSegments.IsEmpty())
	{
		return SpawnAttachedVisualSegment(World, AttachComponent, Settings, ActiveCueTag);
	}

	bool bAnySpawned = false;
	for (const FTBAttackTrailSegment& Segment : Settings.BladeTrail.TrailSegments)
	{
		if (Segment.StartSocket.IsNone() || Segment.EndSocket.IsNone())
		{
			UE_LOG(LogTBAttackVisual, Warning, TEXT("%s: Each trail segment requires both start and end sockets."), *GetName());
			continue;
		}

		FTBAttackVisualSettings SegmentSettings = Settings;
		SegmentSettings.BladeTrail.Attachment.SocketName = Segment.StartSocket;
		SegmentSettings.BladeTrail.TrailEndSocketName = Segment.EndSocket;

		// 앞 구간의 성공 여부와 무관하게 모든 검의 트레일 생성
		const bool bSpawned = SpawnAttachedVisualSegment(World, AttachComponent, SegmentSettings, ActiveCueTag);
		bAnySpawned |= bSpawned;
	}
	return bAnySpawned;
}

bool UTBGameplayCue_AttackVisual::SpawnAttachedVisualSegment(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	const FTBAttackAttachedVisualSettings* Attachment = Settings.GetAttachmentSettings();
	if (!Attachment)
	{
		return false;
	}
	UNiagaraSystem* System = Attachment->NormalSystem.Get();
	USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(AttachComponent);

	const FName TrailEndSocketName = Settings.VisualType == ETBAttackVisualType::BladeTrail ? Settings.BladeTrail.TrailEndSocketName : NAME_None;
	const FName AttachSocketName = Attachment->SocketName.IsNone() ? TrailEndSocketName : Attachment->SocketName;
	const bool bUseSocketTrail = !Attachment->SocketName.IsNone() && !TrailEndSocketName.IsNone();

	if (!World || !IsValid(AttachComponent) || !IsValid(System)
		|| !FMath::IsFinite(Settings.EffectDuration) || Settings.EffectDuration <= 0.0f
		|| (!AttachSocketName.IsNone() && !AttachComponent->DoesSocketExist(AttachSocketName)))
	{
		return false;
	}

	// Skeletal Mesh DI의 Filtered Sockets는 실제 소켓을 사용
	if (bUseSocketTrail && (!Mesh || Settings.BladeTrail.TrailMeshParameterName.IsNone()
		|| !Mesh->GetSocketByName(Attachment->SocketName) || !Mesh->GetSocketByName(TrailEndSocketName)))
	{
		UE_LOG(LogTBAttackVisual, Warning,
			TEXT("%s: Socket trail requires two sockets on %s and a Niagara Skeletal Mesh user parameter."),
			*GetName(), *GetNameSafe(Mesh));
		return false;
	}

	UNiagaraComponent* Particle =
		UNiagaraFunctionLibrary::SpawnSystemAttached(
			System, AttachComponent, AttachSocketName,
			Attachment->LocationOffset, Attachment->RotationOffset,
			EAttachLocation::KeepRelativeOffset,
			true, false, ENCPoolMethod::None, false);

	if (!IsValid(Particle))
	{
		return false;
	}

	Particle->SetRelativeScale3D(Attachment->EffectScale);

	if (bUseSocketTrail)
	{
		const FString ParameterName = Settings.BladeTrail.TrailMeshParameterName.ToString();
		UNiagaraDataInterfaceSkeletalMesh* TrailMeshInterface =
			UNiagaraFunctionLibrary::GetSkeletalMeshDataInterface(Particle, ParameterName);
		if (!TrailMeshInterface)
		{
			UE_LOG(LogTBAttackVisual, Warning,
				TEXT("%s: Niagara system %s requires a Skeletal Mesh user parameter named %s for socket trails."),
				*GetName(), *GetNameSafe(System), *ParameterName);
			Particle->DestroyComponent();
			return false;
		}

		// 실행별 DI에서 현재 시점의 메시와 도신 양끝 지정
		TrailMeshInterface->SourceMode = ENDISkeletalMesh_SourceMode::Source;
		TrailMeshInterface->MeshUserParameter.Parameter = FNiagaraVariable();
		TrailMeshInterface->bRequireCurrentFrameData = true;
		TrailMeshInterface->SetSourceComponentFromBlueprints(Mesh);
		TrailMeshInterface->SetFilteredSocketsFromBlueprints({ Attachment->SocketName, TrailEndSocketName });
	}

	Particle->ComponentTags.Add(EmittingVisualTag);
	if (!ActiveCueTag.IsNone())
	{
		Particle->ComponentTags.Add(ActiveCueTag);
	}

	// 첫 프레임부터 소켓 정보와 스케일을 반영하여 재생
	Particle->Activate(true);

	FTimerHandle CleanupTimer;

	World->GetTimerManager().SetTimer(
		CleanupTimer,
		FTimerDelegate::CreateWeakLambda(
			Particle,
			[Particle, FadeOutDuration = Attachment->TrailFadeOutDuration, bDetach = Attachment->bAttachToCharacterRoot]()
			{
				StopAttachedVisual(Particle, FadeOutDuration, bDetach);
			}),
		Settings.EffectDuration,
		false);

	return true;
}

void UTBGameplayCue_AttackVisual::StopAttachedVisual(UNiagaraComponent* Particle, float FadeOutDuration, bool bDetach)
{
	if (!IsValid(Particle) || !Particle->ComponentHasTag(EmittingVisualTag))
	{
		return;
	}

	// Remove와 안전 타이머가 겹쳐도 한 번만 방출 종료
	Particle->ComponentTags.Remove(EmittingVisualTag);
	UWorld* World = Particle->GetWorld();
	if (!World || !FMath::IsFinite(FadeOutDuration) || FadeOutDuration <= 0.0f)
	{
		Particle->DestroyComponent();
		return;
	}

	if (bDetach)
	{
		Particle->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
	Particle->Deactivate();

	// 잔여 파티클은 자연 소멸, 종료되지 않는 시스템도 지정 시간 이후 회수
	FTimerHandle CleanupTimer;
	World->GetTimerManager().SetTimer(CleanupTimer, FTimerDelegate::CreateWeakLambda(Particle, [Particle]()
	{
		Particle->DestroyComponent();
	}), FadeOutDuration, false);
}

bool UTBGameplayCue_AttackVisual::SpawnBeam(UWorld* World, USkeletalMeshComponent* Mesh, const FVector& TrailEnd, bool bFirstPerson, const FTBAttackVisualSettings& Settings) const
{
	UNiagaraSystem* System = Settings.Firearm.TrailSystem.Get();
	if (Settings.VisualType != ETBAttackVisualType::Firearm || !IsValid(System))
	{
		return false;
	}

	if (!Mesh->DoesSocketExist(Settings.Firearm.MuzzleSocketName))
	{
		UE_LOG(LogTBAttackVisual, Warning,
			TEXT("%s: 총구 소켓 %s를 찾지 못했습니다."),
			*GetNameSafe(Mesh), *Settings.Firearm.MuzzleSocketName.ToString());
		return false;
	}

	const FVector TrailStart = Mesh->GetSocketLocation(Settings.Firearm.MuzzleSocketName);
	const FVector TrailDirection = TrailEnd - TrailStart;
	if (TrailDirection.IsNearlyZero())
	{
		return false;
	}

	UNiagaraComponent* TrailComponent = nullptr;
	if (bFirstPerson)
	{
		// 본인 화면에서는 1인칭 총구 소켓에 부착하여 이동 추적
		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			System, Mesh, Settings.Firearm.MuzzleSocketName, FVector::ZeroVector, FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget, true, false, ENCPoolMethod::None, false);
	}
	else
	{
		// 다른 플레이어 화면에서는 발사 시점의 월드 위치 유지
		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World, System, TrailStart, TrailDirection.Rotation(), FVector::OneVector,
			true, false, ENCPoolMethod::None, false);
	}

	if (!IsValid(TrailComponent))
	{
		return false;
	}

	// 끝점은 발사 당시 서버 판정 위치로 고정
	TrailComponent->SetVariablePosition(TEXT("User.TrailEnd"), TrailEnd);
	TrailComponent->Activate(true);
	return true;
}

bool UTBGameplayCue_AttackVisual::SpawnMuzzle(UWorld* World, USkeletalMeshComponent* Mesh, bool bFirstPerson, const FTBAttackVisualSettings& Settings) const
{
	UNiagaraSystem* System = Settings.Firearm.MuzzleImpactSystem.Get();
	const float Duration = bFirstPerson ? Settings.Firearm.FirstPersonMuzzleImpactDuration : Settings.Firearm.MuzzleImpactDuration;
	if (Settings.VisualType != ETBAttackVisualType::Firearm || !IsValid(System) || !Mesh->DoesSocketExist(Settings.Firearm.MuzzleSocketName)
		|| !FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return false;
	}

	UNiagaraComponent* MuzzleComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		System, Mesh, Settings.Firearm.MuzzleSocketName, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, true, false, ENCPoolMethod::None, false);
	if (!IsValid(MuzzleComponent))
	{
		return false;
	}

	MuzzleComponent->SetRelativeScale3D(Settings.Firearm.MuzzleImpactScale);
	MuzzleComponent->Activate(true);

	// 방출 종료 후 남은 파티클의 수명이 끝나면 자동 정리
	const TWeakObjectPtr<UNiagaraComponent> WeakMuzzleComponent(MuzzleComponent);
	FTimerHandle MuzzleTimer;
	World->GetTimerManager().SetTimer(MuzzleTimer, [WeakMuzzleComponent]()
	{
		if (UNiagaraComponent* Component = WeakMuzzleComponent.Get())
		{
			Component->Deactivate();
		}
	}, Duration, false);

	return true;
}
