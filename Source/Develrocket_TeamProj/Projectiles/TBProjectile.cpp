#include "Projectiles/TBProjectile.h"

#include "AbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Abilities/TBGameplayAbility_Attack.h"
#include "AbilitySystem/GameplayCues/TBImpactFunctionLibrary.h"
#include "Character/TBCharacterBase.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "Net/UnrealNetwork.h"
#include "Projectiles/TBProjectileMovementComponent.h"
#include "TBGameplayTags.h"

ATBProjectile::ATBProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    bReplicates = true;
    SetReplicateMovement(true);

    ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));

    SetRootComponent(ProjectileMesh);

    ProjectileMesh->SetMobility(EComponentMobility::Movable);
    ProjectileMesh->SetCollisionProfileName(TEXT("TBProjectile"));
    ProjectileMesh->SetGenerateOverlapEvents(false);
    ProjectileMesh->SetSimulatePhysics(false);
    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    CoreCollision = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreCollision"));
    CoreCollision->SetupAttachment(ProjectileMesh);
    CoreCollision->SetMobility(EComponentMobility::Movable);
    CoreCollision->SetCollisionProfileName(TEXT("TBProjectile"));
    CoreCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreCollision->SetGenerateOverlapEvents(false);
    CoreCollision->SetSimulatePhysics(false);
    CoreCollision->SetHiddenInGame(true);
    CoreCollision->SetVisibility(false);
    CoreCollision->SetCastShadow(false);

    ProjectileMovement = CreateDefaultSubobject<UTBProjectileMovementComponent>(TEXT("ProjectileMovement"));

    ProjectileMovement->SetUpdatedComponent(ProjectileMesh);

    // 발사 준비 완료 전 이동 비활성화
    ProjectileMovement->bAutoActivate = false;
    ProjectileMovement->PrimaryComponentTick.bStartWithTickEnabled = false;

    ProjectileMovement->bSweepCollision = true;
    ProjectileMovement->bShouldBounce = false;
    ProjectileMovement->bRotationFollowsVelocity = true;

    // 이동 중 겹침 통지의 지연 방지
    ProjectileMovement->bSimulationUseScopedMovement = false;

    ProjectileMovement->InitialSpeed = 1800.0f;
    ProjectileMovement->MaxSpeed = 1800.0f;
    ProjectileMovement->ProjectileGravityScale = 0.0f;
}

void ATBProjectile::BeginPlay()
{
    Super::BeginPlay();

    ConfigureCollisionLayout();

    // 발사 전 충돌 판정 비활성화
    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ApplyVisualState();

    if (!HasAuthority())
    {
        // 서버에서 복제된 위치로 클라이언트 외형 표시
        ProjectileMovement->Deactivate();
        ProjectileMovement->SetComponentTickEnabled(false);
        return;
    }

    GetMovementCollision()->OnComponentHit.AddDynamic(this, &ThisClass::HandleCollision);

    ProjectileMesh->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleOverlap);

    // 관통 여부에 따른 Pawn 충돌 응답 설정
    if (!bUseSeparateDamageCollision)
    {
        ProjectileMesh->SetCollisionResponseToChannel(ECC_Pawn, bPiercing ? ECR_Overlap : ECR_Block);
        ProjectileMesh->SetGenerateOverlapEvents(bPiercing);
    }

    if (AActor* Source = GetOwner())
    {
        // 투사체 이동 시 발사자 충돌 제외
        ProjectileMesh->IgnoreActorWhenMoving(Source, true);
        CoreCollision->IgnoreActorWhenMoving(Source, true);

        if (UPrimitiveComponent* SourceRoot = Cast<UPrimitiveComponent>(Source->GetRootComponent()))
        {
            // 발사자 이동 시 자신의 투사체 충돌 제외
            SourceRoot->IgnoreActorWhenMoving(this, true);
            IgnoredSourceRoot = SourceRoot;
        }
    }

    SetLifeSpan(bChargePreview ? 0.0f : FMath::Max(LifeSeconds, 0.1f));
}

bool ATBProjectile::InitializeAttackDamage(ATBCharacterBase* InAttacker, float InDamage, const TArray<TSubclassOf<AActor>>& InAllowedTargetClasses, bool bInRequireUnblockedAttacker, bool bInUseSlashImpact, const FTBHeadshotSettings& InHeadshotSettings)
{
    if (!HasAuthority() || bLaunched || bResolved || !IsValid(InAttacker) || InAttacker != GetOwner() || !FMath::IsFinite(InDamage) || InDamage <= 0.0f || InAllowedTargetClasses.IsEmpty())
    {
        return false;
    }

    UAbilitySystemComponent* SourceASC = InAttacker->GetAbilitySystemComponent();

    if (!IsValid(SourceASC) || SourceASC->GetAvatarActor() != InAttacker)
    {
        return false;
    }

    // 발사 당시 공격 정보 보관
    DamageSource = InAttacker;
    DamageSourceASC = SourceASC;
    DamageAtLaunch = InDamage;
    HeadshotSettingsAtLaunch = InHeadshotSettings;
    DamageTargetClasses = InAllowedTargetClasses;
    bRequireUnblockedDamageSource = bInRequireUnblockedAttacker;
    bUseSlashImpact = bInUseSlashImpact;

    DamagedActors.Reset();

    return true;
}

UStaticMeshComponent* ATBProjectile::GetMovementCollision() const
{
    return bUseSeparateDamageCollision ? CoreCollision.Get() : ProjectileMesh.Get();
}

void ATBProjectile::ConfigureCollisionLayout()
{
    if (bCollisionLayoutConfigured)
    {
        return;
    }

    const FTransform VisualTransform = ProjectileMesh->GetComponentTransform();
    if (HasAuthority() && ProjectileMesh->GetStaticMesh())
    {
        const FVector VisualSize = ProjectileMesh->GetStaticMesh()->GetBounds().BoxExtent * VisualTransform.GetScale3D().GetAbs() * 2.0f;
        OriginalVisualDiameter = VisualSize.GetMax();
    }

    if (bUseSeparateDamageCollision)
    {
        USceneComponent* PreviousParent = ProjectileMesh->GetAttachParent();
        const FName PreviousSocket = ProjectileMesh->GetAttachSocketName();
        const float Scale = FMath::IsFinite(CoreCollisionScale) ? FMath::Clamp(CoreCollisionScale, 0.01f, 1.0f) : 0.7f;
        // BP에서 지정한 중심 충돌 메시 우선, 미지정 시 기존 외형 메시 사용
        if (!CoreCollision->GetStaticMesh())
        {
            CoreCollision->SetStaticMesh(ProjectileMesh->GetStaticMesh());
        }
        CoreCollision->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        SetRootComponent(CoreCollision);
        FTransform CoreTransform = VisualTransform;
        CoreTransform.SetScale3D(VisualTransform.GetScale3D() * Scale);
        CoreCollision->SetWorldTransform(CoreTransform);
        ProjectileMesh->AttachToComponent(CoreCollision, FAttachmentTransformRules::KeepWorldTransform);
        if (IsValid(PreviousParent))
        {
            // 초기 네트워크 부착이 BeginPlay보다 먼저 도착한 경우도 손 소켓 유지
            CoreCollision->AttachToComponent(PreviousParent, FAttachmentTransformRules::KeepWorldTransform, PreviousSocket);
        }

        // 외곽은 Pawn 후보 수집 전용, 환경 접촉으로 이동을 막지 않음
        ProjectileMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        ProjectileMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        ProjectileMesh->SetGenerateOverlapEvents(false);
        // 관통 시 Pawn 피해는 외곽에서 처리하고 중심은 환경 차단만 담당
        CoreCollision->SetCollisionResponseToChannel(ECC_Pawn, bPiercing ? ECR_Ignore : ECR_Block);
    }

    ProjectileMovement->SetUpdatedComponent(GetMovementCollision());
    if (HasAuthority())
    {
        OriginalRootScale = GetActorScale3D();
        if (PendingFlightDiameter > 0.0f && OriginalVisualDiameter > UE_SMALL_NUMBER)
        {
            FlightScale = PendingFlightDiameter / OriginalVisualDiameter;
            PendingFlightDiameter = 0.0f;
        }
    }
    bCollisionLayoutConfigured = true;
}

bool ATBProjectile::InitializeChargePreview(float StartServerTime, float FullChargeSeconds, float MinDiameter, float MaxDiameter)
{
    const bool bKeepOriginalSize = MinDiameter == 0.0f && MaxDiameter == 0.0f;
    if ((!HasAuthority() && GetIsReplicated()) || bLaunched || bResolved || IsActorBeingDestroyed()
        || !FMath::IsFinite(StartServerTime) || !FMath::IsFinite(FullChargeSeconds) || FullChargeSeconds <= 0.0f
        || !FMath::IsFinite(MinDiameter) || !FMath::IsFinite(MaxDiameter)
        || (!bKeepOriginalSize && (MinDiameter <= 0.0f || MaxDiameter < MinDiameter)))
    {
        return false;
    }

    bChargePreview = true;
    ChargeStartServerTime = StartServerTime;
    ChargeFullSeconds = FullChargeSeconds;
    ChargeMinDiameter = MinDiameter;
    ChargeMaxDiameter = MaxDiameter;
    SetLifeSpan(0.0f);
    ProjectileMovement->Deactivate();
    ProjectileMovement->SetComponentTickEnabled(false);
    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ApplyVisualState();
    ForceNetUpdate();
    return true;
}

bool ATBProjectile::SetFlightScale(float UniformScale)
{
    if (!HasAuthority() || bLaunched || bChargePreview || !FMath::IsFinite(UniformScale) || UniformScale <= 0.0f)
    {
        return false;
    }
    FlightScale = UniformScale;
    PendingFlightDiameter = 0.0f;
    ApplyVisualState();
    ForceNetUpdate();
    return true;
}

bool ATBProjectile::SetFlightDiameter(float Diameter)
{
    if (!HasAuthority() || bLaunched || bChargePreview || !FMath::IsFinite(Diameter) || Diameter <= 0.0f)
    {
        return false;
    }
    if (!bCollisionLayoutConfigured)
    {
        PendingFlightDiameter = Diameter;
        return true;
    }
    return OriginalVisualDiameter > UE_SMALL_NUMBER && SetFlightScale(Diameter / OriginalVisualDiameter);
}

bool ATBProjectile::SetStunPayload(float StunSeconds, TSubclassOf<UGameplayEffect> StunEffect)
{
    if (!HasAuthority() || bLaunched || !FMath::IsFinite(StunSeconds) || StunSeconds < 0.0f)
    {
        return false;
    }
    const UGameplayEffect* Effect = StunEffect.GetDefaultObject();
    if (StunSeconds > 0.0f && (!Effect || Effect->DurationPolicy != EGameplayEffectDurationType::HasDuration
        || !Effect->GetGrantedTags().HasTagExact(TBGameplayTags::State_Stunned)))
    {
        return false;
    }
    HitStunSeconds = StunSeconds;
    HitStunEffect = StunEffect;
    return true;
}

void ATBProjectile::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bChargePreview)
    {
        UpdateChargeVisual();
    }
}

void ATBProjectile::UpdateChargeVisual()
{
    if (!bCollisionLayoutConfigured || OriginalVisualDiameter <= UE_SMALL_NUMBER || ChargeMinDiameter <= 0.0f)
    {
        return;
    }
    const AGameStateBase* GameState = GetWorld()->GetGameState();
    const double ServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float ChargeAlpha = FMath::Clamp(static_cast<float>(ServerTime - ChargeStartServerTime) / FMath::Max(ChargeFullSeconds, UE_SMALL_NUMBER), 0.0f, 1.0f);
    const float Diameter = FMath::Lerp(ChargeMinDiameter, ChargeMaxDiameter, ChargeAlpha);
    SetActorScale3D(OriginalRootScale * (Diameter / OriginalVisualDiameter));
}

void ATBProjectile::ApplyVisualState()
{
    SetActorTickEnabled(bChargePreview);
    if (bChargePreview)
    {
        // 소유자는 로컬 팔에 붙인 미리보기, 나머지는 서버 미리보기 표시
        TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
        for (UPrimitiveComponent* Primitive : Primitives)
        {
            Primitive->SetOwnerNoSee(GetIsReplicated());
            Primitive->SetOnlyOwnerSee(!GetIsReplicated());
        }
        SetLifeSpan(0.0f);
        UpdateChargeVisual();
    }
    else if (bCollisionLayoutConfigured)
    {
        SetActorScale3D(OriginalRootScale * FlightScale);
    }

    // 비행 루프는 충전 미리보기가 아닐 때만 (미리보기에서 발사로 바뀌면 이때 시작)
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (bChargePreview && IsValid(FlightAudio))
        {
            FlightAudio->Stop();
            FlightAudio = nullptr;
        }
        else if (!bChargePreview && FlightLoopSound && !IsValid(FlightAudio))
        {
            FlightAudio = UGameplayStatics::SpawnSoundAttached(FlightLoopSound, ProjectileMesh);
        }
    }
}

void ATBProjectile::OnRep_VisualState()
{
    ApplyVisualState();
}

void ATBProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATBProjectile, FlightScale);
    DOREPLIFETIME(ATBProjectile, bChargePreview);
    DOREPLIFETIME(ATBProjectile, ChargeStartServerTime);
    DOREPLIFETIME(ATBProjectile, ChargeFullSeconds);
    DOREPLIFETIME(ATBProjectile, ChargeMinDiameter);
    DOREPLIFETIME(ATBProjectile, ChargeMaxDiameter);
    DOREPLIFETIME(ATBProjectile, OriginalRootScale);
    DOREPLIFETIME(ATBProjectile, OriginalVisualDiameter);
}

bool ATBProjectile::Launch()
{
    if (!HasAuthority() || !bCollisionLayoutConfigured || bChargePreview || bLaunched || bResolved || IsActorBeingDestroyed() || !ProjectileMesh->GetStaticMesh() || !FMath::IsFinite(ProjectileMovement->InitialSpeed) || ProjectileMovement->InitialSpeed <= 0.0f)
    {
        return false;
    }

    // 즉시 겹침 콜백에 대비한 발사 상태 선행 기록
    bLaunched = true;

    ProjectileMovement->Velocity = GetActorForwardVector() * ProjectileMovement->InitialSpeed;

    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    GetMovementCollision()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

    // 생성 위치에서 이미 겹친 외곽 대상·중심 장애물도 발사 직후 판정
    if (bUseSeparateDamageCollision)
    {
        ResolveSeparatedSweep(FVector::ZeroVector, GetActorQuat(), nullptr);
    }

    if (!bResolved && !IsActorBeingDestroyed())
    {
        ProjectileMovement->Activate(true);
    }

    if (!IsActorBeingDestroyed())
    {
        ForceNetUpdate();
    }

    // 발사 직후 즉시 명중한 경우도 발사 성공 처리
    return true;
}

bool ATBProjectile::ApplyHitDamage(const FHitResult& HitResult)
{
    if (!HasAuthority() || !bLaunched)
    {
        return false;
    }

    ATBCharacterBase* Attacker = DamageSource.Get();

    // 발사 당시 정보와 공통 명중 조건 검증
    if (!UTBGameplayAbility_Attack::IsAllowedDamageHit(Attacker, DamageSourceASC.Get(), HitResult, DamageAtLaunch, DamageTargetClasses, bRequireUnblockedDamageSource))
    {
        return false;
    }

    const TWeakObjectPtr<AActor> TargetKey(HitResult.GetActor());

    if (DamagedActors.Contains(TargetKey))
    {
        return false;
    }

    // 피해 처리 중 재진입에 대비한 선행 기록
    DamagedActors.Add(TargetKey);

    // 진행 방향과 독립적으로 현재 참격 면의 축을 월드 방향으로 변환
    const FVector SlashDirection = GetActorTransform().TransformVectorNoScale(SlashLocalDirection.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector));

    // 관통 시에도 발사 피해량을 유지하고 대상별 명중 피해만 계산
    const float HitDamage = TBHeadshot::CalculateDamage(DamageAtLaunch, HitResult, HeadshotSettingsAtLaunch);
    if (!Attacker->ApplyProjectileDamage(HitResult, HitDamage))
    {
        // 피해 적용에 실패한 대상의 기록 해제
        DamagedActors.Remove(TargetKey);
        return false;
    }

    if (bUseSlashImpact)
    {
        TBImpact::ExecuteSlash(Attacker, HitResult, SlashDirection);
    }

    // 사망한 대상에는 스턴을 남기지 않고, 성공한 피해에만 상태 효과 적용
    UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(HitResult.GetActor());
    UAbilitySystemComponent* SourceASC = DamageSourceASC.Get();
    if (HitStunSeconds > 0.0f && HitStunEffect && IsValid(SourceASC) && IsValid(TargetASC)
        && !TargetASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead))
    {
        FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
        Context.AddHitResult(HitResult);
        const FGameplayEffectSpecHandle StunSpec = SourceASC->MakeOutgoingSpec(HitStunEffect, 1.0f, Context);
        if (StunSpec.IsValid())
        {
            StunSpec.Data->SetDuration(HitStunSeconds, true);
            TargetASC->ApplyGameplayEffectSpecToSelf(*StunSpec.Data.Get());
        }
    }

    return true;
}

void ATBProjectile::HandleCollision(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& HitResult)
{
    if (!HasAuthority() || !bLaunched || bResolved || OtherActor == GetOwner() || OtherActor == GetInstigator())
    {
        return;
    }

    ResolveImpact(HitResult, false);
}

bool ATBProjectile::IsDamageOccluded(const FHitResult& Hit, const FVector& CenterAtHit) const
{
    FVector ContactPoint = Hit.ImpactPoint;
    if (Hit.bStartPenetrating && Hit.GetComponent())
    {
        // 초기 겹침에는 임의의 원점 대신 실제 충돌체의 가까운 점 사용
        const float Distance = Hit.GetComponent()->GetClosestPointOnCollision(CenterAtHit, ContactPoint, Hit.BoneName);
        if (Distance < 0.0f)
        {
            return true;
        }
    }

    if (CenterAtHit.Equals(ContactPoint, UE_KINDA_SMALL_NUMBER))
    {
        return false;
    }

    FCollisionQueryParams Params(SCENE_QUERY_STAT(TBProjectileDamageOcclusion), false, this);
    Params.AddIgnoredActor(GetOwner());
    Params.AddIgnoredActor(GetInstigator());
    Params.AddIgnoredActor(Hit.GetActor());
    FCollisionResponseParams Responses(CoreCollision->GetCollisionResponseToChannels());
    Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
    FHitResult OcclusionHit;
    return GetWorld()->LineTraceSingleByChannel(OcclusionHit, CenterAtHit, ContactPoint, ECC_GameTraceChannel4, Params, Responses);
}

bool ATBProjectile::ResolveSeparatedSweep(const FVector& Delta, const FQuat& NewRotation, FHitResult* OutHit)
{
    if (!bUseSeparateDamageCollision || !HasAuthority() || !bLaunched || bChargePreview)
    {
        return false;
    }
    if (bResolved || IsActorBeingDestroyed())
    {
        return true;
    }

    const FVector Start = CoreCollision->GetComponentLocation();
    const FVector End = Start + Delta;
    FComponentQueryParams Params(SCENE_QUERY_STAT(TBProjectileSeparatedSweep), this);
    Params.AddIgnoredActor(GetOwner());
    Params.AddIgnoredActor(GetInstigator());
    Params.bTraceComplex = false;
    Params.bFindInitialOverlaps = true;

    // 중심 충돌 메시의 단순 형상으로 가장 이른 소멸 지점 계산
    TArray<FHitResult> CoreHits;
    GetWorld()->ComponentSweepMulti(CoreHits, CoreCollision, Start, End, NewRotation, Params);
    FHitResult FirstCoreHit;
    float CoreHitTime = 1.0f;
    bool bHasCoreHit = false;
    for (const FHitResult& Hit : CoreHits)
    {
        if (Hit.bBlockingHit && (!bHasCoreHit || Hit.Time < CoreHitTime))
        {
            bHasCoreHit = true;
            CoreHitTime = Hit.Time;
            FirstCoreHit = Hit;
        }
    }

    // 구·박스 근사가 아닌 원본 메시의 모든 convex를 실제 이동 구간으로 스윕
    TArray<FHitResult> DamageHits;
    GetWorld()->ComponentSweepMulti(DamageHits, ProjectileMesh, Start, End, NewRotation, Params);
    DamageHits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Time < B.Time; });
    TSet<TWeakObjectPtr<AActor>> AttemptedActors;
    for (const FHitResult& Hit : DamageHits)
    {
        if (Hit.Time > CoreHitTime + UE_SMALL_NUMBER)
        {
            break;
        }
        UPrimitiveComponent* TargetComponent = Hit.GetComponent();
        AActor* Target = Hit.GetActor();
        if (!IsValid(Target) || !IsValid(TargetComponent)
            || TargetComponent->GetCollisionObjectType() != ECC_Pawn
            || TargetComponent->GetCollisionResponseToChannel(ECC_GameTraceChannel4) == ECR_Ignore
            || AttemptedActors.Contains(Target))
        {
            continue;
        }

        const FVector CenterAtHit = Start + Delta * Hit.Time;
        if (IsDamageOccluded(Hit, CenterAtHit))
        {
            continue;
        }

        AttemptedActors.Add(Target);
        if (ApplyHitDamage(Hit))
        {
            if (!IsActorBeingDestroyed())
            {
                if (bPiercing)
                {
                    // 대상별 1회 피해 후 남은 대상과 중심의 벽 충돌까지 계속 검사
                    OnHit.Broadcast(Hit);
                    if (bResolved || IsActorBeingDestroyed()) return true;
                    continue;
                }

                CoreCollision->SetWorldLocationAndRotation(CenterAtHit, NewRotation, false, nullptr, ETeleportType::TeleportPhysics);
                ResolveImpact(Hit, true);
            }
            if (OutHit) *OutHit = Hit;
            return true;
        }
        if (IsActorBeingDestroyed())
        {
            return true;
        }
    }

    if (bHasCoreHit)
    {
        // 중심은 피해 성공 여부와 무관하게 모든 차단 접촉에서 소멸
        CoreCollision->SetWorldLocationAndRotation(Start + Delta * CoreHitTime, NewRotation, false, nullptr, ETeleportType::TeleportPhysics);
        ResolveImpact(FirstCoreHit, false);
        if (OutHit) *OutHit = FirstCoreHit;
        return true;
    }
    return false;
}

void ATBProjectile::ResolveImpact(const FHitResult& HitResult, bool bDamageAlreadyApplied)
{
    if (bResolved)
    {
        return;
    }
    bResolved = true;
    ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ProjectileMovement->StopMovementImmediately();
    ProjectileMovement->Deactivate();

    if (!bDamageAlreadyApplied)
    {
        ApplyHitDamage(HitResult);
    }
    OnHit.Broadcast(HitResult);
    if (!IsActorBeingDestroyed())
    {
        Destroy();
    }
}

void ATBProjectile::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    if (!HasAuthority() || !bLaunched || bResolved || bUseSeparateDamageCollision || !bPiercing || !IsValid(OtherActor) || !IsValid(OtherComponent) || OtherActor == this || OtherActor == GetOwner() || OtherActor == GetInstigator() || OtherComponent->GetCollisionObjectType() != ECC_Pawn)
    {
        return;
    }

    FHitResult HitResult = SweepResult;

    // 유효한 Sweep 정보가 없는 초기 겹침 보완
    if (!bFromSweep || HitResult.GetActor() != OtherActor || HitResult.GetComponent() != OtherComponent)
    {
        HitResult = FHitResult(OtherActor, OtherComponent, OtherComponent->GetComponentLocation(), FVector::ZeroVector);

        HitResult.Item = OtherBodyIndex;
    }

    // 관통 대상의 피해 적용 및 명중 통지
    ApplyHitDamage(HitResult);
    OnHit.Broadcast(HitResult);
}

void ATBProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 발사자 측 이동 제외 설정 복구
    if (UPrimitiveComponent* SourceRoot = IgnoredSourceRoot.Get())
    {
        SourceRoot->IgnoreActorWhenMoving(this, false);
    }

    IgnoredSourceRoot.Reset();

    // 사라지는 위치의 명중음, 맵 이동 등으로 정리될 때는 제외
    if (EndPlayReason == EEndPlayReason::Destroyed && !bChargePreview && GetNetMode() != NM_DedicatedServer)
    {
        if (IsValid(FlightAudio))
        {
            FlightAudio->Stop();
        }
        if (ImpactSound)
        {
            UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, GetActorLocation());
        }
    }
    FlightAudio = nullptr;

    if (HasAuthority())
    {
        OnFinished.Broadcast(bLaunched);
    }

    Super::EndPlay(EndPlayReason);
}
