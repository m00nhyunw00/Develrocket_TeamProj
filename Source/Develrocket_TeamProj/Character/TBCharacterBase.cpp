#include "TBCharacterBase.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayEffect.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TBBloodBarComponent.h"
#include "Components/TBHealComponent.h"
#include "GameFramework/PlayerController.h"

#include "Components/TBCharacterMovementComponent.h"
#include "TBGameplayTags.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayEffect_TimedInvulnerable.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "Character/Player/TBPlayer.h"
#include "Components/DecalComponent.h"
#include "Components/TBMeleeTraceComponent.h"
#include "Components/TBOutlineComponent.h"
#include "Framework/TBPlayerState.h"
#include "Projectiles/TBProjectile.h"
#include "Serialization/CustomVersion.h"

namespace
{
    const FGuid ImpactBloodVersionGuid(0xE28368A4, 0x7C9345BB, 0x9C040DE2, 0xB2C2F914);
    constexpr int32 SeparateBloodTypeVersion = 1;
    FCustomVersionRegistration ImpactBloodVersionRegistration(ImpactBloodVersionGuid, SeparateBloodTypeVersion, TEXT("TBImpactBloodType"));
}

void ATBCharacterBase::Serialize(FArchive& Ar)
{
    Ar.UsingCustomVersion(ImpactBloodVersionGuid);
    Super::Serialize(Ar);
}

void ATBCharacterBase::PostLoad()
{
    Super::PostLoad();
    if (GetLinkerCustomVersion(ImpactBloodVersionGuid) < SeparateBloodTypeVersion && BloodImpactCueTag_DEPRECATED.IsValid())
    {
        ImpactBloodType = BloodImpactCueTag_DEPRECATED == TBGameplayTags::GameplayCue_Impact_Blood_Flesh_Green
            ? ETBImpactBloodType::Green : ETBImpactBloodType::Red;
    }
}

FGameplayTag ATBCharacterBase::GetImpactCueTag(ETBImpactType ImpactType) const
{
    const bool bGreen = ImpactBloodType == ETBImpactBloodType::Green;
    if (ImpactType == ETBImpactType::Slash)
    {
        return bGreen ? TBGameplayTags::GameplayCue_Impact_Slash_Flesh_Green : TBGameplayTags::GameplayCue_Impact_Slash_Flesh_Red;
    }
    return bGreen ? TBGameplayTags::GameplayCue_Impact_Blood_Flesh_Green : TBGameplayTags::GameplayCue_Impact_Blood_Flesh_Red;
}

// 기본 이동 컴포넌트를 프로젝트의 커스텀 클래스로 교체
ATBCharacterBase::ATBCharacterBase(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UTBCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick = false;

    // 네트워크에서 캐릭터와 이동 상태 복제
    bReplicates = true;
    SetReplicateMovement(true);

    GetCapsuleComponent()->InitCapsuleSize(34.0f, 88.0f);

    BloodBarComponent = CreateDefaultSubobject<UTBBloodBarComponent>(TEXT("BloodBarComponent"));
    BloodBarComponent->SetupAttachment(GetRootComponent());

    UCharacterMovementComponent* CharacterMovementComp = GetCharacterMovement();

    // 걷기·앉기 속도와 점프 중 이동 제어 설정
    CharacterMovementComp->MaxWalkSpeed = 750.0f;
    CharacterMovementComp->MaxWalkSpeedCrouched = 200.0f;

    CharacterMovementComp->JumpZVelocity = 420.0f;
    CharacterMovementComp->AirControl = 0.25f;

    // 앉기 허용과 자세별 캡슐·눈높이 설정
    CharacterMovementComp->GetNavAgentPropertiesRef().bCanCrouch = true;
    CharacterMovementComp->SetCrouchedHalfHeight(44.0f);

    // 앉기·일어서기 높이 설정
    BaseEyeHeight = 80.0f;
    CrouchedEyeHeight = 48.0f;
    
    MeleeTraceComponent = CreateDefaultSubobject<UTBMeleeTraceComponent>(TEXT("MeleeTraceComponent"));

    OutlineComponent = CreateDefaultSubobject<UTBOutlineComponent>(TEXT("OutlineComponent"));
    
    HealComponent = CreateDefaultSubobject<UTBHealComponent>(TEXT("HealComponent"));
}

void ATBCharacterBase::BeginPlay()
{
    Super::BeginPlay();

    // 프로젝트에 등록된 Projectile 오브젝트 채널
    constexpr ECollisionChannel ProjectileChannel = ECC_GameTraceChannel4;

    // 투사체의 캡슐 판정 제외
    GetCapsuleComponent()->SetCollisionResponseToChannel(ProjectileChannel, ECR_Ignore);

    // 전신 스켈레탈 메시의 투사체 피격 판정
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    GetMesh()->SetCollisionObjectType(ECC_Pawn);
    GetMesh()->SetCollisionResponseToChannel(ProjectileChannel, ECR_Block);
    GetMesh()->SetGenerateOverlapEvents(true);

    // 서버 화면에 보이지 않아도 피격 충돌체의 뼈 위치 갱신
    if (HasAuthority())
    {
        GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }
}

void ATBCharacterBase::SetCharacterOutlineColor(float Red, float Green, float Blue)
{
    OutlineComponent->SetOutlineColor(Red, Green, Blue);
}

void ATBCharacterBase::UpdateDeathVisuals(bool bDead)
{
    OutlineComponent->SetOutlineSuppressed(bDead);
    BloodBarComponent->SetOwnerDead(bDead);
}

UAbilitySystemComponent* ATBCharacterBase::GetAbilitySystemComponent() const
{
    return AbilitySystemComponent.Get();
}

UTBAbilitySystemComponent* ATBCharacterBase::GetTBAbilitySystemComponent() const
{
    return AbilitySystemComponent.Get();
}

FActiveGameplayEffectHandle ATBCharacterBase::ApplyInvulnerability(float Duration)
{
    UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
    if (!HasAuthority() || !IsValid(ASC) || ASC->GetAvatarActor() != this)
    {
        return {};
    }

    FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
    Context.AddSourceObject(this);

    // 시간 무적: 시간이 끝나면 엔진이 GE를 제거하며 자동 해제
    if (Duration > 0.0f)
    {
        FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UTBGameplayEffect_TimedInvulnerable::StaticClass(), 1.0f, Context);
        if (!Spec.IsValid())
        {
            return {};
        }
        Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Duration, Duration);
        return ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }

    // 해제할 때까지 무적 (Infinite GE, 호출한 쪽이 핸들로 해제)
    if (!InvulnerabilityEffectClass)
    {
        return {};
    }
    return ASC->ApplyGameplayEffectToSelf(InvulnerabilityEffectClass.GetDefaultObject(), 1.0f, Context);
}

void ATBCharacterBase::RemoveInvulnerability(FActiveGameplayEffectHandle Handle)
{
    UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
    if (HasAuthority() && IsValid(ASC) && Handle.IsValid() && Handle.GetOwningAbilitySystemComponent() == ASC)
    {
        ASC->RemoveActiveGameplayEffect(Handle);
    }
}

void ATBCharacterBase::SetMontageInvulnerability(const FBranchingPointNotifyPayload& Payload, const UAnimNotifyState* Window, bool bBegin)
{
    if (!HasAuthority() || !Window || !Payload.SkelMeshComponent
        || Payload.SkelMeshComponent != GetMesh() || Payload.MontageInstanceID == INDEX_NONE)
    {
        return;
    }

    const FInvulnerabilityWindowKey Key(Payload.MontageInstanceID, Window);

    // 종료 시점에는 몽타주가 이미 중단되었을 수 있으므로 키만으로 정리
    if (!bBegin)
    {
        CloseInvulnerabilityWindow(Key);
        return;
    }

    UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    UAnimMontage* Montage = Cast<UAnimMontage>(Payload.SequenceAsset);
    UGameplayAbility* Ability = IsValid(ASC) ? ASC->GetAnimatingAbility() : nullptr;
    FAnimMontageInstance* Instance = Anim && Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;

    // 현재 이 캐릭터의 어빌리티가 재생하는 몽타주인지 확인
    if (!IsValid(Ability) || !Ability->IsActive() || ASC->GetCurrentMontage() != Montage
        || !Instance || Instance->GetInstanceID() != Payload.MontageInstanceID
        || InvulnerabilityWindows.Contains(Key))
    {
        return;
    }

    const FActiveGameplayEffectHandle Handle = ApplyInvulnerability();
    if (!Handle.IsValid())
    {
        return;
    }

    InvulnerabilityWindows.Add(Key, Handle);
    Ability->OnGameplayAbilityEnded.AddWeakLambda(this,
        [this, Key](UGameplayAbility*)
        {
            CloseInvulnerabilityWindow(Key);
        });
}

UTBMeleeTraceComponent* ATBCharacterBase::GetMeleeTraceComponent() const
{
    return MeleeTraceComponent.Get();
}

bool ATBCharacterBase::GetAttackDamage(const FGameplayTag& AttackId, float& OutDamage) const
{
    OutDamage = 0.0f;
    return false;
}

bool ATBCharacterBase::ApplyHitscanDamage(const FHitResult& HitResult, float Damage)
{
    return false;
}

bool ATBCharacterBase::ApplyMeleeDamage(const FHitResult& HitResult, float Damage)
{
    return false;
}

bool ATBCharacterBase::ApplyProjectileDamage(const FHitResult& HitResult, float Damage)
{
    return false;
}

ATBProjectile* ATBCharacterBase::SpawnAttackProjectile(TSubclassOf<ATBProjectile> ProjectileClass, const FTransform& SpawnTransform)
{
    UWorld* World = GetWorld();

    if (!HasAuthority() || IsActionBlocked() || !World || !ProjectileClass || !SpawnTransform.IsValid())
    {
        return nullptr;
    }

    FActorSpawnParameters SpawnParameters;
    SpawnParameters.Owner = this;
    SpawnParameters.Instigator = this;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    return World->SpawnActor<ATBProjectile>(ProjectileClass, SpawnTransform, SpawnParameters);
}

UPrimitiveComponent* ATBCharacterBase::GetMeleeTraceMesh() const
{
    return GetMesh();
}

void ATBCharacterBase::BeginMeleeTrace(USkeletalMeshComponent* SourceMesh)
{
    // 서버의 3인칭 메시에서만 판정 시작
    if (HasAuthority() && SourceMesh == GetMesh() && !IsActionBlocked() && MeleeTraceComponent)
    {
        MeleeTraceComponent->StartTrace();
    }
}


void ATBCharacterBase::EndMeleeTrace(USkeletalMeshComponent* SourceMesh)
{
    // 사망·스턴 상태에서도 종료 요청 허용
    if (HasAuthority() && SourceMesh == GetMesh() && MeleeTraceComponent)
    {
        MeleeTraceComponent->StopTrace();
    }
}

void ATBCharacterBase::InitializeAbilitySystem(UAbilitySystemComponent* InASC, AActor* InOwnerActor)
{
    UTBAbilitySystemComponent* TBASC = Cast<UTBAbilitySystemComponent>(InASC);

    if (!IsValid(TBASC) || !IsValid(InOwnerActor))
    {
        return;
    }

    // 다른 ASC로 교체하기 전에 기존 캐릭터 연결 정리
    if (AbilitySystemComponent && AbilitySystemComponent.Get() != InASC)
    {
        UninitializeAbilitySystem();
    }

    AbilitySystemComponent = TBASC;

    // ASC의 소유 액터와 현재 캐릭터 연결
    if (AbilitySystemComponent->GetOwnerActor() != InOwnerActor || AbilitySystemComponent->GetAvatarActor() != this)
    {
        AbilitySystemComponent->InitAbilityActorInfo(InOwnerActor, this);
    }
    else
    {
        AbilitySystemComponent->RefreshAbilityActorInfo();
    }

    if (!StunnedTagChangedHandle.IsValid())
    {
        StunnedTagChangedHandle = AbilitySystemComponent->RegisterGameplayTagEvent(TBGameplayTags::State_Stunned, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleStunnedTagChanged);
        if (AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Stunned))
        {
            HandleStunnedTagChanged(TBGameplayTags::State_Stunned, 1);
        }
    }

    if (BloodBarComponent) BloodBarComponent->BindAbilitySystem(AbilitySystemComponent.Get());
}

void ATBCharacterBase::UninitializeAbilitySystem()
{
    if (BloodBarComponent) BloodBarComponent->UnbindAbilitySystem();

    if (IsValid(AbilitySystemComponent.Get()) && StunnedTagChangedHandle.IsValid())
    {
        AbilitySystemComponent->RegisterGameplayTagEvent(TBGameplayTags::State_Stunned, EGameplayTagEventType::NewOrRemoved).Remove(StunnedTagChangedHandle);
    }
    StunnedTagChangedHandle.Reset();
    
    TArray<FInvulnerabilityWindowKey> WindowKeys;
    InvulnerabilityWindows.GetKeys(WindowKeys);
    for (const FInvulnerabilityWindowKey& Key : WindowKeys)
    {
        CloseInvulnerabilityWindow(Key);
    }
    
    if (IsValid(AbilitySystemComponent.Get()) && AbilitySystemComponent->GetAvatarActor() == this)
    {
        // 이전 Pawn에서 실행 중인 전투 Ability 취소
        const FGameplayTagContainer CombatTags(TBGameplayTags::Ability_Combat);
        AbilitySystemComponent->CancelAbilities(&CombatTags);

        // ASC를 유지하고 현재 캐릭터의 Avatar 연결만 해제
        AbilitySystemComponent->SetAvatarActor(nullptr);
    }

    // 직접 소유한 ASC는 유지하고 PlayerState 등 외부 소유 ASC의 참조만 해제
    if (!IsValid(AbilitySystemComponent.Get()) || AbilitySystemComponent->GetOwner() != this)
    {
        AbilitySystemComponent = nullptr;
    }
}

void ATBCharacterBase::HandleStunnedTagChanged(const FGameplayTag Tag, int32 NewCount)
{
    if (NewCount <= 0 || !IsValid(AbilitySystemComponent.Get()) || AbilitySystemComponent->GetAvatarActor() != this)
    {
        return;
    }

    if (HasAuthority())
    {
        // 각 Ability의 종료 경로로 몽타주·돌진·도약·타이머까지 함께 정리
        const FGameplayTagContainer CombatTags(TBGameplayTags::Ability_Combat);
        AbilitySystemComponent->CancelAbilities(&CombatTags);
        if (MeleeTraceComponent) MeleeTraceComponent->StopTrace();
        if (AAIController* AIController = Cast<AAIController>(GetController())) AIController->StopMovement();
    }

    // 속도 상한만 낮추면 남는 관성·예약 입력도 스턴 시작 시 제거
    StopJumping();
    ConsumeMovementInputVector();
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->StopMovementImmediately();
        Movement->ClearAccumulatedForces();
    }
}

bool ATBCharacterBase::DispatchRangedAttackHit(AActor& Target, float Damage, AActor* DamageSource, const FHitResult& HitResult)
{
    if (ATBCharacterBase* Character = Cast<ATBCharacterBase>(&Target))
    {
        return Character->ReceiveRangedAttackHit(Damage, DamageSource, HitResult);
    }
    return Target.Implements<UTBHitInterface>() && ITBHitInterface::Execute_ReceiveAttackHit(&Target, Damage, DamageSource, HitResult);
}

bool ATBCharacterBase::ReceiveRangedAttackHit(float Damage, AActor* DamageSource, const FHitResult& HitResult)
{
    const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
    if (HasAuthority() && IsValid(ASC) && FMath::IsFinite(Damage) && Damage > 0.0f
        && !ASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable) && CanReceiveAttack(Damage)
        && TryDodgeRangedAttack())
    {
        return false;
    }
    return ITBHitInterface::Execute_ReceiveAttackHit(this, Damage, DamageSource, HitResult);
}

bool ATBCharacterBase::ReceiveAttackHit_Implementation(float Damage, AActor* DamageSource, const FHitResult& HitResult)
{
    // 피격 대상의 ASC와 자식 클래스가 지정한 피해 GE를 가져온다.
    UAbilitySystemComponent* TargetASC = GetAbilitySystemComponent();
    const TSubclassOf<UGameplayEffect> EffectClass = GetAttackDamageEffect();
    
    if (!HasAuthority() || !IsValid(TargetASC) || !EffectClass
        || !FMath::IsFinite(Damage) || Damage <= 0.0f
        || TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable)
        || TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby)   // 로비에서는 피해 없음
        || !CanReceiveAttack(Damage))
    {
        return false;
    }
    
    // 피격 캐릭터의 피해 감소를 반영하고 최종 피해량 검증
    Damage = ModifyIncomingAttackDamage(Damage);

    if (!FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return false;
    }
    
    // 공격자 ASC가 있으면 공격자 컨텍스트를 사용한다. Citizen은 기존처럼 자신의 ASC를 사용한다.
    UAbilitySystemComponent* SourceASC = IsValid(DamageSource) ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(DamageSource) : nullptr;
    UAbilitySystemComponent* SpecASC = UseSourceASCForAttackEffect() && IsValid(SourceASC) ? SourceASC : TargetASC;
    FGameplayEffectContextHandle Context = SpecASC->MakeEffectContext();
    
    if (IsValid(DamageSource))
    {
        Context.AddSourceObject(DamageSource);
        
        if (UseSourceASCForAttackEffect() && !IsValid(SourceASC))
        {
            Context.AddInstigator(DamageSource, DamageSource);
        }
    }
    
    // 기존 피해 GE의 부호 규칙에 맞춰 Data.Damage에 음수 피해량을 전달한다.
    const FGameplayEffectSpecHandle Spec = SpecASC->MakeOutgoingSpec(EffectClass, 1.0f, Context);
    
    if (!Spec.IsValid()) 
    {
        return false;
    }
    
    Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Damage, -Damage);

    const FGameplayAttribute Blood = UTBAttributeSetBase::GetBloodAttribute();
    const float BloodBefore = TargetASC->GetNumericAttribute(Blood);
    if (!TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).WasSuccessfullyApplied())
    {
        return false;
    }
    
    // 피해 GE 적용 전후의 Blood 차이만큼 공격자 강화 게이지 충전
    const float AppliedDamage = BloodBefore - TargetASC->GetNumericAttribute(Blood);
    const APawn* AttackerPawn = Cast<APawn>(DamageSource);
    if (IsValid(AttackerPawn) && AttackerPawn != this && AppliedDamage > 0.0f)
    {
        if (ATBPlayerState* AttackerState = AttackerPawn->GetPlayerState<ATBPlayerState>())
        {
            AttackerState->RecordDamageDealt(AppliedDamage);
        }
    }

    // 공통 처리 이후 몬스터의 Stagger, Citizen의 출혈 등 개별 반응을 실행
    OnAttackApplied(Damage, DamageSource);
    if (AppliedDamage > 0.0f && IsValid(DamageSource) && DamageSource != this)
    {
        if (IsValid(AttackerPawn) && Cast<APlayerController>(AttackerPawn->GetController()))
        {
            if (UTBBloodBarComponent* AttackerBar = AttackerPawn->FindComponentByClass<UTBBloodBarComponent>())
            {
                AttackerBar->RecordAttackedTarget(this);
            }
        }
        if (ATBPlayer* Attacker = Cast<ATBPlayer>(DamageSource)) Attacker->NotifyCombatOutlineTarget(this);
        if (ATBPlayer* Victim = Cast<ATBPlayer>(this)) Victim->NotifyCombatOutlineTarget(Cast<ATBCharacterBase>(DamageSource));
    }
    return true;
}

bool ATBCharacterBase::CanReceiveAttack(float Damage) const
{
    return true;
}

TSubclassOf<UGameplayEffect> ATBCharacterBase::GetAttackDamageEffect() const
{
    return nullptr;
}

void ATBCharacterBase::OnAttackApplied(float Damage, AActor* DamageSource)
{
}

void ATBCharacterBase::ClearHitImpactDecals_Implementation()
{
    // 피격 Cue에서 생성한 데칼 식별 태그
    static const FName HitImpactDecalTag(TEXT("TB.HitImpactDecal"));

    // 제거 중 컴포넌트 목록 변경에 대비한 사전 수집
    TInlineComponentArray<UDecalComponent*> Decals(this);

    for (UDecalComponent* Decal : Decals)
    {
        // 유효한 피격 데칼만 제거
        if (IsValid(Decal) && Decal->ComponentHasTag(HitImpactDecalTag))
        {
            Decal->DestroyComponent();
        }
    }
}

void ATBCharacterBase::CloseInvulnerabilityWindow(const FInvulnerabilityWindowKey& Key)
{
    FActiveGameplayEffectHandle Handle;
    if (InvulnerabilityWindows.RemoveAndCopyValue(Key, Handle))
    {
        RemoveInvulnerability(Handle);
    }
}

void ATBCharacterBase::UnPossessed()
{
    Super::UnPossessed();

    // 직접 소유한 ASC는 빙의가 해제되어도 캐릭터와 함께 유지
    if (!IsValid(AbilitySystemComponent.Get()) || AbilitySystemComponent->GetOwner() != this)
    {
        UninitializeAbilitySystem();
    }
}

void ATBCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UninitializeAbilitySystem();

    Super::EndPlay(EndPlayReason);
}

bool ATBCharacterBase::IsMovementBlocked() const
{
    // ASC가 유효하지 않거나 현재 캐릭터가 Avatar로 연결되지 않은 동안 이동 차단 판정
    if (!IsValid(AbilitySystemComponent.Get()) || AbilitySystemComponent->GetAvatarActor() != this)
    {
        return true;
    }

    return AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Dead)
        || AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Stunned)
        || AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_MovementBlocked);
}

bool ATBCharacterBase::IsActionBlocked() const
{
    // ASC 미연결 또는 다른 Avatar 연결 상태에서 행동 차단
    if (!IsValid(AbilitySystemComponent.Get()) || AbilitySystemComponent->GetAvatarActor() != this)
    {
        return true;
    }

    return AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Dead)
        || AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Stunned)
        || AbilitySystemComponent->HasMatchingGameplayTag(TBGameplayTags::State_Draining);
}

bool ATBCharacterBase::LineTraceByChannel(FHitResult& OutHit, const FVector& Start, const FVector& End, ECollisionChannel TraceChannel) const
{
    // 이전 호출의 충돌 정보 초기화
    OutHit = FHitResult();

    const UWorld* World = GetWorld();

    // 월드 및 시작·끝 좌표의 유효성 검증
    if (!World || Start.ContainsNaN() || End.ContainsNaN())
    {
        return false;
    }

    // 기존 공격과 동일한 단순 충돌 검사
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TBCharacterLineTrace), false);

    // 호출한 캐릭터와 해당 캐릭터 소유 컴포넌트 제외
    QueryParams.AddIgnoredActor(this);

    // 지정한 채널에서 처음 발견한 블로킹 충돌 반환
    return World->LineTraceSingleByChannel(OutHit, Start, End, TraceChannel, QueryParams);
}
