#include "AbilitySystem/GameplayCues/TBGameplayCue_AttackVisual.h"

#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBAttackAfterimageComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceSkeletalMesh.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogTBAttackVisual, Log, All);

namespace
{
	const FName EmittingVisualTag(TEXT("TB.AttackVisual.Emitting"));

	ATBPlayer* ResolveVisualPlayer(AActor* MyTarget, const FGameplayCueParameters& Parameters)
	{
		ATBPlayer* Player = Cast<ATBPlayer>(Parameters.EffectCauser.Get());
		return IsValid(Player) ? Player : Cast<ATBPlayer>(MyTarget);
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

	if (IsValid(Settings.AfterimageMaterial.Get()))
	{
		return SpawnBodyAfterimage(Player, Settings);
	}
	if (!IsValid(Mesh))
	{
		return false;
	}

	USceneComponent* AttachComponent = Settings.bAttachToCharacterRoot ? Player->GetRootComponent() : Mesh;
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

	if (IsValid(Settings.AfterimageMaterial.Get()))
	{
		return SpawnBodyAfterimage(Player, Settings, ActiveCueTag);
	}

	USceneComponent* AttachComponent = Settings.bAttachToCharacterRoot ? Player->GetRootComponent()
		: (Player->IsLocallyControlled() ? Player->GetFirstPersonMesh() : Player->GetMesh());
	return SpawnAttachedVisual(Player->GetWorld(), AttachComponent, Settings, ActiveCueTag);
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
	TInlineComponentArray<UTBAttackAfterimageComponent*> Afterimages(Player);
	for (UTBAttackAfterimageComponent* Component : Afterimages)
	{
		if (IsValid(Component) && Component->ComponentHasTag(ActiveCueTag))
		{
			Component->StopEmission();
		}
	}

	TInlineComponentArray<UNiagaraComponent*> Components(Player);
	for (UNiagaraComponent* Component : Components)
	{
		if (IsValid(Component) && Component->ComponentHasTag(ActiveCueTag))
		{
			StopAttachedVisual(Component, Settings.TrailFadeOutDuration, Settings.bAttachToCharacterRoot);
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

bool UTBGameplayCue_AttackVisual::SpawnBodyAfterimage(ATBPlayer* Player, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	if (!IsValid(Player) || !Player->GetWorld() || !IsValid(Player->GetMesh()) || !IsValid(Settings.AfterimageMaterial.Get()))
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
	if (!Afterimage->Start(Player->GetMesh(), Settings.AfterimageMaterial.Get(), Settings.EffectDuration, Settings.SnapshotLifetime, Settings.SnapshotInterval, Settings.AfterimageOpacity))
	{
		Afterimage->DestroyComponent();
		return false;
	}
	return true;
}

bool UTBGameplayCue_AttackVisual::SpawnAttachedVisual(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	// 몸 트레일은 한 번만 재생하고, 기존 BP의 단일 소켓 설정은 그대로 유지
	if (Settings.bAttachToCharacterRoot || Settings.TrailSegments.IsEmpty())
	{
		return SpawnAttachedVisualSegment(World, AttachComponent, Settings, ActiveCueTag);
	}

	bool bAnySpawned = false;
	for (const FTBAttackTrailSegment& Segment : Settings.TrailSegments)
	{
		if (Segment.StartSocket.IsNone() || Segment.EndSocket.IsNone())
		{
			UE_LOG(LogTBAttackVisual, Warning, TEXT("%s: Each trail segment requires both start and end sockets."), *GetName());
			continue;
		}

		FTBAttackVisualSettings SegmentSettings = Settings;
		SegmentSettings.SocketName = Segment.StartSocket;
		SegmentSettings.TrailEndSocketName = Segment.EndSocket;

		// 앞 구간의 성공 여부와 무관하게 모든 검의 트레일 생성
		const bool bSpawned = SpawnAttachedVisualSegment(World, AttachComponent, SegmentSettings, ActiveCueTag);
		bAnySpawned |= bSpawned;
	}
	return bAnySpawned;
}

bool UTBGameplayCue_AttackVisual::SpawnAttachedVisualSegment(UWorld* World, USceneComponent* AttachComponent, const FTBAttackVisualSettings& Settings, FName ActiveCueTag) const
{
	UNiagaraSystem* System = Settings.NormalSystem.Get();
	USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(AttachComponent);

	const FName AttachSocketName = Settings.SocketName.IsNone() ? Settings.TrailEndSocketName : Settings.SocketName;
	const bool bUseSocketTrail = !Settings.SocketName.IsNone() && !Settings.TrailEndSocketName.IsNone();

	if (!World || !IsValid(AttachComponent) || !IsValid(System)
		|| !FMath::IsFinite(Settings.EffectDuration) || Settings.EffectDuration <= 0.0f
		|| (!AttachSocketName.IsNone() && !AttachComponent->DoesSocketExist(AttachSocketName)))
	{
		return false;
	}

	// Skeletal Mesh DI의 Filtered Sockets는 실제 소켓을 사용
	if (bUseSocketTrail && (!Mesh || Settings.TrailMeshParameterName.IsNone()
		|| !Mesh->GetSocketByName(Settings.SocketName) || !Mesh->GetSocketByName(Settings.TrailEndSocketName)))
	{
		UE_LOG(LogTBAttackVisual, Warning,
			TEXT("%s: Socket trail requires two sockets on %s and a Niagara Skeletal Mesh user parameter."),
			*GetName(), *GetNameSafe(Mesh));
		return false;
	}

	UNiagaraComponent* Particle =
		UNiagaraFunctionLibrary::SpawnSystemAttached(
			System, AttachComponent, AttachSocketName,
			Settings.LocationOffset, Settings.RotationOffset,
			EAttachLocation::KeepRelativeOffset,
			true, false, ENCPoolMethod::None, false);

	if (!IsValid(Particle))
	{
		return false;
	}

	Particle->SetRelativeScale3D(Settings.EffectScale);

	if (bUseSocketTrail)
	{
		const FString ParameterName = Settings.TrailMeshParameterName.ToString();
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
		TrailMeshInterface->SetFilteredSocketsFromBlueprints({ Settings.SocketName, Settings.TrailEndSocketName });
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
			[Particle, FadeOutDuration = Settings.TrailFadeOutDuration, bDetach = Settings.bAttachToCharacterRoot]()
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
	UNiagaraSystem* System = Settings.TrailSystem.Get();
	if (!IsValid(System))
	{
		return false;
	}

	if (!Mesh->DoesSocketExist(Settings.MuzzleSocketName))
	{
		UE_LOG(LogTBAttackVisual, Warning,
			TEXT("%s: 총구 소켓 %s를 찾지 못했습니다."),
			*GetNameSafe(Mesh), *Settings.MuzzleSocketName.ToString());
		return false;
	}

	const FVector TrailStart = Mesh->GetSocketLocation(Settings.MuzzleSocketName);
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
			System, Mesh, Settings.MuzzleSocketName, FVector::ZeroVector, FRotator::ZeroRotator,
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
	UNiagaraSystem* System = Settings.MuzzleImpactSystem.Get();
	const float Duration = bFirstPerson ? Settings.FirstPersonMuzzleImpactDuration : Settings.MuzzleImpactDuration;
	if (!IsValid(System) || !Mesh->DoesSocketExist(Settings.MuzzleSocketName)
		|| !FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return false;
	}

	UNiagaraComponent* MuzzleComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		System, Mesh, Settings.MuzzleSocketName, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, true, false, ENCPoolMethod::None, false);
	if (!IsValid(MuzzleComponent))
	{
		return false;
	}

	MuzzleComponent->SetRelativeScale3D(Settings.MuzzleImpactScale);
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
