#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Drain.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "TBGameplayTags.h"
#include "Character/Player/TBPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "DefaultLevelSequenceInstanceData.h"

UTBGameplayAbility_Drain::UTBGameplayAbility_Drain()
{
	SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Interaction_Drain));
	ActivationOwnedTags.AddTag(TBGameplayTags::State_Draining);
	ActivationOwnedTags.AddTag(TBGameplayTags::State_MovementBlocked);
}

bool UTBGameplayAbility_Drain::CanStartInteraction(const FGameplayAbilityActorInfo* ActorInfo, AActor* Target) const
{
	if (!Super::CanStartInteraction(ActorInfo, Target))
	{
		return false;
	}
	
	const ATBPlayer* Player = ActorInfo ? Cast<ATBPlayer>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UCharacterMovementComponent* MovementComponent = IsValid(Player) ? Player->GetCharacterMovement() : nullptr;

	// 점프 요청 또는 지상 이외의 상태에서 흡혈 시작 차단
	return IsValid(Player)
		&& IsValid(MovementComponent)
		&& !Player->bPressedJump
		&& MovementComponent->IsMovingOnGround();
}

bool UTBGameplayAbility_Drain::PrepareInteraction(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, AActor* Target)
{
	if (!Super::PrepareInteraction(Handle, ActorInfo, ActivationInfo, Target))
	{
		return false;
	}

	ATBPlayer* Player = Cast<ATBPlayer>(ActorInfo->AvatarActor.Get());
	if (!IsValid(Player))
	{
		return false;
	}

	// 몽타주 우선순위: GA 기본값(GA_CR_Drain 등 직업별 자식) → 플레이어 BP의 흡혈 몽타주 → 시민 몽타주
	// 부모(Interaction)가 실행마다 시민 몽타주로 덮어쓰므로, 직업별 값은 인스턴스가 아니라 CDO에서 읽음
	// (1인칭은 섞이지 않도록 3인칭과 같은 출처에서 함께 교체, 비어 있으면 재생 안 함)
	const UTBGameplayAbility_Drain* Defaults = GetClass()->GetDefaultObject<UTBGameplayAbility_Drain>();
	if (Defaults && Defaults->ThirdPersonMontage)
	{
		ThirdPersonMontage = Defaults->ThirdPersonMontage;
		FirstPersonMontage = Defaults->FirstPersonMontage;
	}
	else if (UAnimMontage* PlayerDrainMontage = Player->GetDrainMontage())
	{
		ThirdPersonMontage = PlayerDrainMontage;
		FirstPersonMontage = Player->GetDrainFirstPersonMontage();
	}

	// 3인칭 몽타주가 흡혈 완료 시점(서버 판정)을 정하므로 필수, 1인칭은 컷신 카메라 중 보이지 않아 선택
	if (!ThirdPersonMontage)
	{
		return false;
	}

	// 전투 취소·입력 정리 실패 시 중단
	if (!PrepareDrainInput(Handle, ActorInfo, ActivationInfo))
	{
		return false;
	}

	// 플레이어 방향 정렬

	// 플레이어에서 시민으로 향하는 수평 방향 계산
	FVector ToTarget = Target->GetActorLocation() - Player->GetActorLocation();
	ToTarget.Z = 0.0f;

	// 수평 위치가 겹치는 경우 기존 몸체 방향 유지
	const float TargetYaw = ToTarget.IsNearlyZero()
		? Player->GetActorRotation().Yaw
		: ToTarget.Rotation().Yaw;

	// 몸체는 상하·좌우 기울기 없이 수평 정면만, 카메라는 시민을 살짝 내려다보도록 -7도
	const FRotator BodyRotation(0.0f, TargetYaw, 0.0f);
	const FRotator FacingRotation(-7.0f, TargetYaw, 0.0f);

	// 이후 시민 정렬에서 사용할 플레이어 몸체 방향 적용 (Pitch가 들어가면 전신 메시가 앞으로 기울어짐)
	Player->SetActorRotation(BodyRotation);

	if (APlayerController* PC = Cast<APlayerController>(Player->GetController()))
	{
		// 현재 프레임에 누적된 회전 입력 정리
		PC->RotationInput = FRotator::ZeroRotator;

		// 플레이어 카메라 방향 정렬
		PC->SetControlRotation(FacingRotation);

		// 서버의 확정 방향을 소유 클라이언트에 전달
		if (ActorInfo->IsNetAuthority())
		{
			PC->ClientSetRotation(FacingRotation, true);
		}
	}

	// 흡혈 카메라 연출은 키를 누른 플레이어 화면에서만 재생 (방향 정렬 이후 원점 계산)
	if (ActorInfo->IsLocallyControlled())
	{
		StartDrainCamera(Player);
	}

	// [서버] 흡혈 몽타주는 PlayerState의 ASC를 통해 다른 클라에 복제되는데 PlayerState는 갱신 빈도가 낮음(기본 1회/초)
	// 시민 Victim 몽타주는 상태 변경 즉시 전송(ForceNetUpdate)되므로, 이번 프레임에 같이 보내 시작 시점을 맞춤
	if (ActorInfo->IsNetAuthority())
	{
		if (AActor* ASCOwner = ActorInfo->OwnerActor.Get())
		{
			ASCOwner->ForceNetUpdate();
		}
	}

	return true;
}

void UTBGameplayAbility_Drain::CleanupInteraction(const FGameplayAbilityActorInfo* ActorInfo, AActor* Target)
{
	// 성공·취소·예측 거부 등 모든 종료 경로에서 카메라 시퀀스 정리
	StopDrainCamera();

	Super::CleanupInteraction(ActorInfo, Target);
}

void UTBGameplayAbility_Drain::StartDrainCamera(ATBPlayer* Player)
{
	// 시퀀스가 지정되지 않아도 흡혈 자체는 진행
	if (!DrainCameraSequence || !IsValid(Player))
	{
		return;
	}

	// InstancePerActor 재사용 대비, 남아 있는 이전 시퀀스 정리
	StopDrainCamera();

	// 현재 플레이어 위치와 수평 방향 (정렬 시 들어간 Pitch 제거)
	const FTransform PlayerOrigin(FRotator(0.0f, Player->GetActorRotation().Yaw, 0.0f), Player->GetActorLocation());

	// 제작 레벨의 뱀파이어 위치를 기준으로 찍힌 카메라 키를 현재 플레이어 기준으로 옮기는 원점
	const FTransform SequenceOrigin = CameraAuthoredOrigin.Inverse() * PlayerOrigin;

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bAutoPlay = false;
	Settings.bDisableLookAtInput = true;

	ALevelSequenceActor* SequenceActor = nullptr;
	ULevelSequencePlayer* SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(Player, DrainCameraSequence, Settings, SequenceActor);
	if (!SequencePlayer || !SequenceActor)
	{
		return;
	}

	CutscenePlayer = SequencePlayer;
	CutsceneActor = SequenceActor;
	CutsceneCharacter = Player;

	// 1인칭 게임이라 평소 숨겨둔 전신 메시를 컷신 동안 소유 플레이어에게 표시
	Player->SetDrainCutsceneView(true);

	// 절대 Transform 섹션(카메라)에 적용할 원점 지정
	SequenceActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(SequenceActor->DefaultInstanceData))
	{
		InstanceData->TransformOrigin = SequenceOrigin;
	}

	SequencePlayer->Play();
}

void UTBGameplayAbility_Drain::StopDrainCamera()
{
	// 정지 시 Camera Cut이 원래 뷰 타깃으로 복귀
	if (CutscenePlayer)
	{
		CutscenePlayer->Stop();
	}

	if (IsValid(CutsceneActor))
	{
		CutsceneActor->Destroy();
	}

	// 1인칭 표시로 복귀
	if (ATBPlayer* Player = CutsceneCharacter.Get())
	{
		Player->SetDrainCutsceneView(false);
	}

	CutscenePlayer = nullptr;
	CutsceneActor = nullptr;
	CutsceneCharacter.Reset();
}



bool UTBGameplayAbility_Drain::PrepareDrainInput(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!IsValid(ASC))
	{
		return false;
	}

	// 실행 중인 전투 어빌리티 취소 (지상 검사를 통과한 뒤에만 취소되도록 코드에서 처리)
	const FGameplayTagContainer CombatTags(TBGameplayTags::Ability_Combat);
	ASC->CancelAbilities(&CombatTags, nullptr, this);

	// 다른 어빌리티 취소 중 연쇄 반응으로 이 어빌리티가 끝났는지 확인
	if (!IsActive())
	{
		return false;
	}

	// 흡혈 시작 전 남아 있는 이동 입력 정리
	if (ATBPlayer* Player = Cast<ATBPlayer>(ActorInfo->AvatarActor.Get()))
	{
		Player->ResetInputForDraining();
	}

	return true;
}