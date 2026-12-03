#pragma once

#include "CoreMinimal.h"
#include "Character/TBCharacterBase.h"
#include "TBPlayer.generated.h"

class UInputAction;
class USoundBase;
class UCameraComponent;
class UTBInteractionComponent;
class UTBStealthComponent;
class UTBBloodAbsorptionComponent;
class ATBPlayerState;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UAnimMontage;
class UCharacterMovementComponent;
struct FInputActionValue;
class ULevelSequence;
class ULevelSequencePlayer;
class ALevelSequenceActor;

USTRUCT()
struct FTBBloodPulseHit
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Target;

	UPROPERTY()
	double ServerExpiration = 0.0;

	UPROPERTY()
	int64 PoolGeneration = -1;
};

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBPlayer : public ATBCharacterBase
{
	GENERATED_BODY()

public:
	// 생성 및 갱신 ----------------------

	ATBPlayer(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(Client, Reliable)
	void ClientStartBloodPulse(FVector_NetQuantize Origin, float MaxRadius, float ExpansionSeconds, double ServerStart);

	UFUNCTION(Client, Reliable)
	void ClientRevealBloodPulseHits(const TArray<FTBBloodPulseHit>& Hits);

	void NotifyCombatOutlineTarget(ATBCharacterBase* Target);

	UFUNCTION(Client, Unreliable)
	void ClientRevealCombatTarget(ATBCharacterBase* Target, double ServerExpiration, int64 PoolGeneration);

	// 피격 방향 표시용: 맞은 본인에게만 공격 원점 전달 (연출이므로 Unreliable)
	UFUNCTION(Client, Unreliable)
	void ClientNotifyDamageTaken(FVector_NetQuantize Origin, AActor* DamageSource);

	// 태양빛 피해(1초마다): 피해 HUD + 체력 실루엣 불 효과 (연출이므로 Unreliable)
	UFUNCTION(Client, Unreliable)
	void ClientNotifySunlightDamage(FVector_NetQuantize SunOrigin);

	UFUNCTION(Client, Reliable)
	void ClientPlayScoreAbsorption(FVector_NetQuantize Source, int32 FragmentCount, float Duration, double ServerStart);

	// 피격 목소리 (GC_Player_DamageTaken이 각 화면에서 호출), 쿨다운 중이거나 사망·미지정이면 nullptr
	USoundBase* ConsumeHurtVoice();

	// 이 캐릭터의 공격이 맞았을 때 피드백 소리(명중 지점 Impact 소리, 히트마커 소리)를 낼지
	bool ShouldPlayHitFeedbackSounds() const { return bPlayHitFeedbackSounds; }

	// 명중 피드백용: 몬스터·적 플레이어에게 피해가 들어갔을 때 때린 본인에게만 알림 (연출이므로 Unreliable)
	UFUNCTION(Client, Unreliable)
	void ClientNotifyHitConfirmed(bool bKilled, uint8 HitIndex);   // HitIndex: 근접 몇 번째 타 (0 = 구분 없음)

	// 빙의 및 네트워크 초기화 ----------------------

	// 서버 빙의 및 클라이언트의 PlayerState·Controller 갱신 처리
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void OnRep_Controller() override;
	virtual void PawnClientRestart() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 입력 바인딩 ----------------------

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// 기본 공격 입력 요청 ----------------------

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartPrimaryAttack();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StopPrimaryAttack();

	// 보조 행동 입력 요청 및 유지 상태 ----------------------

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartSecondaryAction();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StopSecondaryAction();

	bool IsSecondaryInputHeld() const
	{
		return bSecondaryInputHeld;
	}
	
	UFUNCTION(BlueprintPure, Category = "Combat|Aim")
	bool IsAiming() const;

	// 이동기 입력 요청 ----------------------

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartMobility();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StopMobility();

	// 구르기 시작 방향으로 몸체 정렬 및 종료 후 시선 방향 복귀
	void BeginRollBodyRotation(double TargetYaw, float RotationDuration);
	void FinishRollBodyRotation(float InterpSpeed, float YawTolerance);

	UFUNCTION(BlueprintPure, Category = "Character|Stealth")
	UTBStealthComponent* GetStealthComponent() const { return StealthComponent.Get(); }

	// 근접 공격 및 스킬 입력 요청 ----------------------

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartMeleeAttack();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartSkill1();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StopSkill1();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StartSkill2();

	UFUNCTION(BlueprintCallable, Category = "Character|Combat")
	virtual void StopSkill2();

	// 점프·앉기 상태 전환 ----------------------

	// 기본 점프 검사 전에 실제 앉기 상태 해제
	virtual void CheckJumpInput(float DeltaTime) override;
	virtual void OnJumped_Implementation() override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;

	// 착지 후 유지 중인 앉기 입력 복구
	virtual void Landed(const FHitResult& Hit) override;

	// 앉기 시작·종료에 따른 카메라 높이 갱신
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	// 공격 및 피해 처리 ----------------------
	
	// 서버에서 한 발을 검사하고 공격·탄착 연출 후 충돌 결과 반환
	FHitResult TraceHitscanShot(
		const FGameplayTag& AttackVisualCueTag,
		const FGameplayTag& DefaultImpactCueTag,
		float TraceRange,
		bool bDrawTrace,
		bool bEnhanced = false);

	// PlayerState에서 기능별 공격력 조회
	virtual bool GetAttackDamage(const FGameplayTag& AttackId, float& OutDamage) const override;

	virtual bool ApplyHitscanDamage(const FHitResult& HitResult, float Damage) override;

	virtual bool ApplyMeleeDamage(const FHitResult& HitResult, float Damage) override;

	virtual bool ApplyProjectileDamage(const FHitResult& HitResult, float Damage) override;

	// 전신 메시의 피지컬 에셋 머리 바디 명중 여부
	bool IsHeadshotHit(const FHitResult& HitResult) const;
	
	// 서버 피해 적용
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Player|Damage")
	bool ApplyDamage(float Damage, AActor* DamageSource);

	// 상호작용 입력 액션 (대화 위젯이 같은 키로 대사를 넘기기 위해 조회)
	UInputAction* GetInteractAction() const { return InteractAction; }

	// 흡혈 처리 ----------------------
	
	// 흡혈 시작 시 이동 입력과 점프·앉기 유지 상태 정리
	void ResetInputForDraining();

	// 이 캐릭터 전용 흡혈 몽타주 (비어 있으면 대상 시민의 몽타주 사용)
	UAnimMontage* GetDrainMontage() const { return DrainMontage; }
	UAnimMontage* GetDrainFirstPersonMontage() const { return DrainFirstPersonMontage; }

	// 전신 메시에 포함된 무기 본 (Hide Weapon 노티파이가 사용)
	const TArray<FName>& GetWeaponBonesToHide() const { return WeaponBonesToHide; }

	// 흡혈 컷신 카메라 중 소유 플레이어에게 전신 메시를 보이고 1인칭 메시를 숨김 (false면 원래 1인칭 표시로 복귀)
	void SetDrainCutsceneView(bool bCutsceneView);

	// 사망 상태 및 처리 ----------------------

	UFUNCTION(BlueprintPure, Category = "Player|State")
	bool IsDead() const;

	void Die(ATBPlayerState* Killer = nullptr);

	// 캐릭터별 사망 연출을 보장할 최소 부활 대기시간
	virtual float GetMinimumRespawnDelay() const { return 0.0f; }

	// 사망 태그 변화에 따른 캐릭터 상태 갱신
	void HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount);

	// 카메라 반동 ----------------------

	// 실제 조준 회전에 더할 반동 예약, InReturnTime은 기존 BP 호출 호환용
	UFUNCTION(BlueprintCallable, Category = "Camera|Recoil", meta = (AdvancedDisplay = "InReturnTime"))
	void StartCameraRecoil(float InPitch, float InRiseTime, float InReturnTime);

	// 조준 상태에 따른 최종 카메라 시야각 조절
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	bool TryGetFirstPersonCameraLocation(FVector& OutLocation) const;

	// 1인칭 메시 접근 ----------------------

	UFUNCTION(BlueprintPure, Category = "Character|Mesh")
	USkeletalMeshComponent* GetFirstPersonMesh() const
	{
		return FirstPersonMesh.Get();
	}
	
	// 무기 소켓 월드 위치 조회 ----------------------
	
	bool TryGetWeaponSocketLocation(FName SocketName, FVector& OutLocation) const;
	
	// Tab키 Leaderboard
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LeaderboardAction;
	
	void InputLeaderboardStarted();
	void InputLeaderboardCompleted();
	

protected:
	// 초기화 및 공통 피격 처리 확장 ----------------------

	virtual void BeginPlay() override;

	// 부활로 죽은 폰이 제거될 때 데스 카메라 정리
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 공통 사망 상태와 카메라 적용 이후의 캐릭터별 연출 시작
	virtual void OnDeathPresentationStarted() {}

	virtual bool CanReceiveAttack(float Damage) const override;
	virtual TSubclassOf<UGameplayEffect> GetAttackDamageEffect() const override;
	virtual void OnAttackApplied(float Damage, AActor* DamageSource) override;

	// 세 공격 방식에서 공유하는 플레이어 피해 전달
	bool ApplyAttackDamage(const FHitResult& HitResult, float Damage, bool bRangedAttack = false);

	// 헤드샷으로 인정할 피지컬 에셋 바디의 본 이름
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Headshot")
	TArray<FName> HeadshotBoneNames = { FName(TEXT("head")) };

	// 맞았을 때 캐릭터 목소리 (직업 BP에서 지정, 비우면 목소리 없음)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> HurtVoiceSound;

	// 연속 피격 시 목소리가 겹치지 않도록 두는 최소 간격
	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0.0", Units = "s"))
	float HurtVoiceCooldown = 0.6f;

	double LastHurtVoiceTime = -1.0;

	// 끄면 이 캐릭터가 때렸을 때 명중 소리·히트마커 소리를 내지 않음 (이펙트·히트마커 표시는 유지)
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	bool bPlayHitFeedbackSounds = true;

	// 로컬 어빌리티 입력 전달 ----------------------

	void PressAbilityInput(const FGameplayTag& InputTag);
	void ReleaseAbilityInput(const FGameplayTag& InputTag);

	// 카메라 및 높이 설정 ----------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	// 앉기·일어서기 시 카메라 높이 전환 속도
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (ClampMin = "0.1"))
	float CameraHeightInterpSpeed = 20.0f;

	// 구르기 카메라 하강·복귀 속도, 높이는 기존 Crouch 설정 공유
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Roll", meta = (ClampMin = "0.1"))
	float RollCameraHeightInterpSpeed = 30.0f;

	// 카메라 반동 설정 ----------------------

	// 캐릭터별 반동 강도 배율
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Recoil", meta = (ClampMin = "0.0"))
	float RecoilMultiplier = 1.0f;

	// 조준 중 한 발의 반동 및 발당 상한 배율
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AimRecoilMultiplier = 0.5f;

	// 한 발당 최대 상승 각도, 기존 BP에 저장된 값 재사용
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Recoil", meta = (ClampMin = "0.0", DisplayName = "Max Recoil Pitch Per Shot", Units = "deg"))
	float MaxRecoilPitch = 1.0f;

	// 기본 시야각은 CameraComponent 설정 사용
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim", meta = (ClampMin = "5.0", ClampMax = "170.0"))
	float AimFieldOfView = 55.0f;

	// 조준 확대·복귀 보간 속도
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim", meta = (ClampMin = "0.1"))
	float AimInterpSpeed = 12.0f;
	
	// 조준 중 시점 입력 감도 배율
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Aim", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AimLookSensitivityMultiplier = 0.5f;

	// 1인칭 팔 메시 ----------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	// 무기 메시 및 부착 설정 ----------------------

	// 소유 플레이어에게 표시할 총
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> FirstPersonWeaponMesh;

	// 다른 플레이어에게 표시할 총
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> ThirdPersonWeaponMesh;

	// 두 무기 컴포넌트에서 공유할 총 메시
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TObjectPtr<UStaticMesh> WeaponMeshAsset;

	// 팔 메시와 전신 메시에서 사용할 공통 소켓 이름
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FName WeaponSocketName = TEXT("GunSocket");

	// 무기가 별도 컴포넌트가 아니라 전신 메시에 포함된 경우, 무기 숨김(Hide Weapon) 노티파이가 함께 숨길 본
	// 예: 아마나이 쌍검 = weapon_l, weapon_r (자식 본까지 함께 숨겨짐)
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TArray<FName> WeaponBonesToHide;

	// 상호작용 탐지 ----------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UTBInteractionComponent> InteractionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stealth")
	TObjectPtr<UTBStealthComponent> StealthComponent;

	UPROPERTY(VisibleAnywhere, Category = "Blood Absorption")
	TObjectPtr<UTBBloodAbsorptionComponent> BloodAbsorptionComponent;

	// 흡혈 몽타주 (캐릭터마다 스켈레톤이 달라 플레이어 쪽에서 지정) ----------------------

	// 전신 메시에서 재생할 흡혈 몽타주
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Drain")
	TObjectPtr<UAnimMontage> DrainMontage;

	// 1인칭 팔 메시에서 재생할 흡혈 몽타주 (선택)
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Drain")
	TObjectPtr<UAnimMontage> DrainFirstPersonMontage;

	// 사망 카메라 (3인칭 연출) ----------------------

	// 사망 시 소유 클라이언트에서 재생할 카메라 시퀀스 (비어 있으면 연출 없이 기존처럼 처리)
	UPROPERTY(EditDefaultsOnly, Category = "Death|Cutscene")
	TObjectPtr<ULevelSequence> DeathCameraSequence;

	// 시퀀스 제작 레벨에서 캐릭터가 서 있던 Transform (카메라 키 원점 보정용)
	UPROPERTY(EditDefaultsOnly, Category = "Death|Cutscene")
	FTransform DeathCameraAuthoredOrigin;

	// 이동·시점 입력 액션 ----------------------

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	// 점프·앉기 입력 액션 ----------------------

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;

	// 공격·보조 행동·이동기 입력 액션 ----------------------

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PrimaryAttackAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SecondaryAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MobilityAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MeleeAction;

	// 스킬·재장전 입력 액션 ----------------------

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> Skill1Action;
	
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> Skill2Action;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ReloadAction;

	// 상호작용·일시정지 입력 액션 ----------------------

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PauseAction;

	// 로비 직업 선택 팝업 열기 (로비가 아니면 HUD에 위젯이 없어 무시됨)
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ClassSelectAction;

private:
	// 구르기 시작 정렬과 어빌리티 종료 이후의 몸체 회전 복귀 상태
	// 구르기 태그 회수 후에도 카메라 복귀가 끝날 때까지 전용 속도 유지
	bool bRollCameraHeightTransition = false;

	void UpdateRollBodyRotation(float DeltaSeconds);
	void ClearRollBodyRotation(bool bRestoreControllerYaw);
	// 몸체 정렬 중에도 애니메이션 루트 모션의 이동 방향 유지
	FTransform AlignRollRootMotion(const FTransform& WorldRootMotion, UCharacterMovementComponent* Movement, float DeltaSeconds);
	bool bHasRollRotationOverride = false;
	bool bRollRotationStarting = false;
	bool bRollRotationRecovering = false;
	bool bRollSavedUseControllerRotationYaw = true;
	// 시작 시 확정한 이동 방향으로 최단 경로 회전
	double RollStartYaw = 0.0;
	// 원격 캐릭터의 루트 모션 예측에도 동일한 이동 방향 적용
	UPROPERTY(Replicated)
	double RollTargetYaw = 0.0;
	UPROPERTY(Replicated)
	bool bRollRootMotionDirectionLocked = false;
	float ActiveRollStartRotationDuration = 0.1f;
	float RollStartRotationElapsed = 0.0f;
	float ActiveRollRecoveryInterpSpeed = 12.0f;
	float ActiveRollRecoveryYawTolerance = 1.0f;

	friend class UTBBloodPulseCameraModifier;
	void UpdateBloodPulseVisual();
	void ClearViewedCombatIndicators();

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Blood Pulse")
	TObjectPtr<UMaterialInterface> BloodPulseMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BloodPulseMaterialInstance;

	double BloodPulseServerStart = 0.0;
	float BloodPulseExpansionSeconds = 0.0f;
	float BloodPulseMaxRadius = 0.0f;
	bool bBloodPulseReachedMaxRadius = false;

	// GAS 및 HUD 연결 ----------------------

	// PlayerState의 ASC를 현재 캐릭터에 연결
	void InitializeFromPlayerState();

	// 소유 플레이어 HUD와 PlayerState의 ASC 연결
	void TryBindLocalHUD();

	// 메시 및 카메라 초기 설정 ----------------------

	// 메시의 표시·애니메이션 모드·충돌 규칙 적용
	void ConfigurePlayerMeshes();

	// 무기 메시 적용 및 소켓 부착
	void InitializeWeaponMeshes();

	// 현재 눈높이에 맞춘 카메라 위치 설정
	void UpdateCameraHeight();

	// 이동·시점 입력 처리 ----------------------

	// 이동 입력 유지 중 취소 구간 확인 및 이동 처리
	void InputMove(const FInputActionValue& Value);

	void InputLook(const FInputActionValue& Value);

	// 점프 입력 처리 ----------------------

	void InputJumpStarted();
	void InputJumpStopped();

	// 착지·이동 중단·Pawn 교체 시 이 Pawn이 추가한 점프 태그만 회수
	void ClearJumpTag();
	virtual void UninitializeAbilitySystem() override;
	bool bOwnsJumpTag = false;

	// 앉기 입력 및 유지 상태 ----------------------

	void InputCrouchStarted();
	void InputCrouchStopped();

	// 실제 앉기 상태와 별도로 보관하는 Ctrl 입력 의도
	bool bCrouchInputHeld = false;

	// 기본 공격 입력 처리 ----------------------

	void InputPrimaryAttackStarted();
	void InputPrimaryAttackStopped();

	// 보조 행동 입력 상태 ----------------------

	// 로컬 조준 화면의 즉시 복구에 사용하는 우클릭 입력 상태
	bool bSecondaryInputHeld = false;

	// 근접 공격 입력 시작 처리 ----------------------
	
	void InputMeleeStarted();

	// 스킬 입력 처리 ----------------------

	void InputSkill1Started();
	void InputSkill1Stopped();
	
	void InputSkill2Started();
	void InputSkill2Stopped();

	// 재장전 입력 처리 ----------------------

	void InputReloadStarted();

	// 상호작용·일시정지 입력 처리 ----------------------

	void InputInteractStarted();
	void InputPauseStarted();
	void InputClassSelectStarted();

	// 카메라 반동 계산 및 실행 상태 ----------------------

	// 남은 반동을 실제 조준 회전에 더하고 자동 복귀 없이 유지
	void UpdateCameraRecoil(float DeltaSeconds);

	// 연속 발사 시 아직 적용하지 못한 반동과 남은 상승 시간
	float RemainingRecoilPitch = 0.0f;
	float RemainingRecoilTime = 0.0f;
	
	// 현재 카메라의 FOV(시야각) 저장 변수 ----------------------
	float CurrentViewFOV = -1.0f;

	// 사망 처리 상태 ----------------------

	// 사망 처리 중복 방지
	UPROPERTY(ReplicatedUsing = OnRep_PawnDead)
	bool bPawnDead = false;

	UFUNCTION()
	void OnRep_PawnDead();

	// 사망 카메라 재생 상태 ----------------------

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> DeathCutscenePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> DeathCutsceneActor;

	// 죽은 위치·몸 방향 기준으로 사망 카메라 시퀀스 재생 (소유 클라이언트 전용)
	void PlayDeathCamera();

	// 사망 카메라 정지 및 시퀀스 액터 제거
	void StopDeathCamera();
};
