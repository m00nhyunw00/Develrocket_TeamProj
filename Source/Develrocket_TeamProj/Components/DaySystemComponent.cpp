#include "Components/DaySystemComponent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystemComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/DirectionalLightComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "Framework/TBLevelManager.h"
#include "Framework/TBCapturePoint.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PCG/CityLayoutCoordinator.h"
#include "TBGameplayTags.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/SoftObjectPath.h"

ADayCycleController::ADayCycleController()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;
}

void ADayCycleController::InitializeCycle(ADirectionalLight* Light, float CycleSeconds)
{
	if (!HasAuthority() || !IsValid(Light) || CycleState.bInitialized) return;
	if (!Light->GetRootComponent() || Light->GetRootComponent()->Mobility != EComponentMobility::Movable)
	{
		UE_LOG(LogTemp, Warning, TEXT("DaySystemComponent: Directional Light의 Mobility를 Movable로 설정하세요."));
		return;
	}
	LocalLight = Light;
	CycleState.LightName = Light->GetFName();
	CycleState.InitialRotation = Light->GetActorRotation();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	CycleState.StartServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	CycleState.CycleSeconds = FMath::Max(1.0f, CycleSeconds);
	CycleState.bInitialized = true;
	ForceNetUpdate();
}

void ADayCycleController::OnRep_CycleState()
{
	LocalLight = nullptr;
	UpdateSunRotation();
}

void ADayCycleController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSunRotation();
}

void ADayCycleController::UpdateSunRotation()
{
	if (!CycleState.bInitialized || !GetWorld()) return;
	if (!IsValid(LocalLight))
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			if (It->GetFName() == CycleState.LightName) { LocalLight = *It; break; }
		}
	}
	if (!IsValid(LocalLight)) return;
	FRotator Rotation;
	if (TryGetSunRotation(Rotation))
	{
		LocalLight->SetActorRotation(Rotation);
		UpdateSunState();
	}
}

bool ADayCycleController::TryGetSunRotation(FRotator& OutRotation) const
{
	if (!CycleState.bInitialized || !GetWorld()) return false;
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState && GetNetMode() == NM_Client) return false;
	const float ServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const float Elapsed = FMath::Max(0.0f, ServerTime - CycleState.StartServerTime);
	OutRotation = CycleState.InitialRotation;
	OutRotation.Pitch += FMath::Fmod(Elapsed / CycleState.CycleSeconds, 1.0f) * 360.0f;
	return true;
}

ADayCycleController::FTBSunStateChanged ADayCycleController::OnSunStateChanged;

void ADayCycleController::UpdateSunState()
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(LocalLight))
	{
		return;
	}

	// DaySystemComponent의 노출 판정과 같은 기준 (빛이 위에서 내려오면 낮)
	const bool bSunUp = -LocalLight->GetActorForwardVector().Z > 0.0;
	if (bLastSunUp.IsSet() && bLastSunUp.GetValue() != bSunUp)
	{
		OnSunStateChanged.Broadcast(GetWorld(), bSunUp);
	}
	bLastSunUp = bSunUp;
}

void ADayCycleController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADayCycleController, CycleState);
}

UDaySystemComponent::UDaySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	static const ConstructorHelpers::FClassFinder<UGameplayEffect> DefaultSunlightDamageEffect(
		TEXT("/Game/_Game/Blueprints/AbilitySystem/GE_SunlightDamage"));
	SunlightDamageEffect = DefaultSunlightDamageEffect.Class;
}

bool UDaySystemComponent::TryGetDayNightDialAngle(float& OutAngle)
{
	UWorld* World = GetWorld();
	if (!World) return false;

	const double Now = World->GetTimeSeconds();
	if (Now >= NextDialSourceSearchTime)
	{
		NextDialSourceSearchTime = Now + 1.0;
		if (!DialCity.IsValid())
		{
			DialCity = Cast<ACityLayoutCoordinator>(UGameplayStatics::GetActorOfClass(this, ACityLayoutCoordinator::StaticClass()));
		}
		if (!DialCycleController.IsValid())
		{
			DialCycleController = Cast<ADayCycleController>(UGameplayStatics::GetActorOfClass(this, ADayCycleController::StaticClass()));
		}
	}

	if (ACityLayoutCoordinator* City = DialCity.Get())
	{
		double Hour;
		if (!City->TryGetBattlefieldHour(Hour)) return false;

		// 낮과 밤의 길이가 달라도 전환 시각에 각각 반 바퀴 완료
		constexpr double Dawn = ACityLayoutCoordinator::DawnHour;
		constexpr double Dusk = ACityLayoutCoordinator::DuskHour;
		if (Hour > Dawn && Hour < Dusk)
		{
			OutAngle = -180.0 + 180.0 * (Hour - Dawn) / (Dusk - Dawn);
		}
		else
		{
			const double NightHour = Hour < Dusk ? Hour + 24.0 : Hour;
			OutAngle = 180.0 * (NightHour - Dusk) / (24.0 + Dawn - Dusk);
		}
		return true;
	}

	const ADayCycleController* Controller = DialCycleController.Get();
	FRotator SunRotation;
	if (!Controller || !Controller->TryGetSunRotation(SunRotation)) return false;
	OutAngle = FRotator::NormalizeAxis(SunRotation.Pitch);
	return true;
}

void UDaySystemComponent::BeginPlay()
{
	Super::BeginPlay();
	const ATBLevelManager* Manager = Cast<ATBLevelManager>(GetOwner());
	if (!Manager || !Manager->HasAuthority()) return;

	if (!ExplicitSunLight.IsValid() && IsValid(DirectionalLight))
	{
		// GetComponent()는 에디터 전용 → 패키징 빌드에도 있는 GetLightComponent 사용
		ExplicitSunLight = Cast<UDirectionalLightComponent>(DirectionalLight->GetLightComponent());
	}

	// 명시된 태양이 없을 때 Directional Light가 하나인 레벨만 자동 연결
	if (!IsValid(DirectionalLight))
	{
		TArray<AActor*> Lights;
		UGameplayStatics::GetAllActorsOfClass(this, ADirectionalLight::StaticClass(), Lights);
		if (Lights.Num() == 1) DirectionalLight = Cast<ADirectionalLight>(Lights[0]);
	}

	EnsureDayCycleController();
	TraceSunlight();
	GetWorld()->GetTimerManager().SetTimer(TraceTimer, this, &ThisClass::TraceSunlight, FMath::Max(0.05f, TraceInterval), true);
}

void UDaySystemComponent::SetDirectionalLight(ADirectionalLight* InLight)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	UDaySystemComponent* LevelDaySystem = GetLevelDaySystem();
	if (!LevelDaySystem) return;
	if (LevelDaySystem != this)
	{
		LevelDaySystem->SetDirectionalLight(InLight);
		return;
	}
	DirectionalLight = InLight;
	ExplicitSunLight = IsValid(InLight) ? Cast<UDirectionalLightComponent>(InLight->GetLightComponent()) : nullptr;
	NextSunlightDamageTimes.Reset();
	EnsureDayCycleController();
	TraceSunlight();
}

void UDaySystemComponent::SetSunLightComponent(UDirectionalLightComponent* InLight)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	UDaySystemComponent* LevelDaySystem = GetLevelDaySystem();
	if (!LevelDaySystem) return;
	if (LevelDaySystem != this)
	{
		LevelDaySystem->SetSunLightComponent(InLight);
		return;
	}
	ExplicitSunLight = InLight;
	NextSunlightDamageTimes.Reset();
	TraceSunlight();
}

UDaySystemComponent* UDaySystemComponent::GetLevelDaySystem() const
{
	const ATBLevelManager* Manager = Cast<ATBLevelManager>(GetOwner());
	if (!Manager)
	{
		Manager = Cast<ATBLevelManager>(UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()));
	}
	return Manager ? Manager->DaySystem.Get() : nullptr;
}

void UDaySystemComponent::EnsureDayCycleController()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(DirectionalLight) || !GetWorld()) return;
	for (TActorIterator<ADayCycleController> It(GetWorld()); It; ++It)
	{
		It->InitializeCycle(DirectionalLight, FullCycleSeconds);
		return;
	}
	if (ADayCycleController* Controller = GetWorld()->SpawnActor<ADayCycleController>())
	{
		Controller->InitializeCycle(DirectionalLight, FullCycleSeconds);
	}
}

UDirectionalLightComponent* UDaySystemComponent::ResolveSunLight(double Now)
{
	if (UDirectionalLightComponent* Light = ExplicitSunLight.Get()) return Light;
	if (UDirectionalLightComponent* Light = CitySunLight.Get()) return Light;

	if (Now >= NextSunSearchTime)
	{
		// The city graph can spawn the sky Blueprint after the level manager begins play.
		NextSunSearchTime = Now + 1.0;
		static const FSoftClassPath DayNightCycleClass(
			TEXT("/Game/_Assets/_Original/DayNightCycle/Components/BP_DayNightCycle.BP_DayNightCycle_C"));
		static const FName SunComponentName(TEXT("DirectionalLight"));
		if (UClass* SkyClass = DayNightCycleClass.ResolveClass())
		{
			for (TActorIterator<AActor> It(GetWorld(), SkyClass); It; ++It)
			{
				TInlineComponentArray<UDirectionalLightComponent*> Lights(*It);
				for (UDirectionalLightComponent* Light : Lights)
				{
					if (Light->GetFName() == SunComponentName)
					{
						CitySunLight = Light;
						return Light;
					}
					if (Light->IsUsedAsAtmosphereSunLight() && Light->GetAtmosphereSunLightIndex() == 0)
					{
						CitySunLight = Light;
					}
				}
				if (CitySunLight.IsValid()) return CitySunLight.Get();
			}
		}
	}

	return IsValid(DirectionalLight) ? Cast<UDirectionalLightComponent>(DirectionalLight->GetLightComponent()) : nullptr;
}

void UDaySystemComponent::TraceSunlight()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(Day_TraceSunlight);
	const ATBLevelManager* Manager = Cast<ATBLevelManager>(GetOwner());
	UWorld* World = GetWorld();
	if (!Manager || !Manager->HasAuthority() || !World) return;

	const double Now = World->GetTimeSeconds();
	if (!SunlightCity.IsValid() && Now >= NextSunlightCitySearchTime)
	{
		NextSunlightCitySearchTime = Now + 1.0;
		SunlightCity = Cast<ACityLayoutCoordinator>(UGameplayStatics::GetActorOfClass(this, ACityLayoutCoordinator::StaticClass()));
	}
	bool bIsNight = false;
	if (ACityLayoutCoordinator* City = SunlightCity.Get()) City->TryGetBattlefieldNight(bIsNight);
	UDirectionalLightComponent* Sun = ResolveSunLight(Now);
	bHasValidSunTrace = IsValid(Sun);
	bSunTraceClear = false;
	const FVector TowardSun = bHasValidSunTrace ? -Sun->GetForwardVector() : FVector::ZeroVector;
	const bool bSunIsUp = TowardSun.Z > 0.0 && Sun->Intensity > 0.0f && Sun->IsVisible();
	const bool bMatchReady = Manager->IsLocalCityReady() && Manager->IsMatchStarted();
	const FVector Ray = TowardSun * FMath::Max(1.0f, TraceDistance);
	TArray<TWeakObjectPtr<ATBCapturePoint>, TInlineAllocator<8>> CapturePoints;
	if (bMatchReady && bSunIsUp)
	{
		for (TActorIterator<ATBCapturePoint> Point(World); Point; ++Point)
		{
			if (!Point->IsConsumed()) CapturePoints.Add(*Point);
		}
	}

	for (auto It = NextSunlightDamageTimes.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}

	for (TActorIterator<ATBPlayer> It(World); It; ++It)
	{
		ATBPlayer& Player = **It;
		FVector CameraLocation;
		const bool bValidPlayerTrace = bHasValidSunTrace && bMatchReady && !Player.IsDead()
			&& Player.TryGetFirstPersonCameraLocation(CameraLocation);
		bool bProtectedByCapturePoint = false;
		if (bValidPlayerTrace)
		{
			bProtectedByCapturePoint = CapturePoints.ContainsByPredicate([&Player](const auto& Entry)
			{
				const ATBCapturePoint* Point = Entry.Get();
				return Point && Point->IsPlayerInRange(Player);
			});
		}
		const bool bExposed = bValidPlayerTrace && bSunIsUp && !bProtectedByCapturePoint
			&& TracePlayer(Player, *Sun, CameraLocation, Ray);
		bSunTraceClear |= bExposed;

		// Keep existing character Blueprints' sunlight queries working without a second timer.
		if (UDaySystemComponent* PlayerDaySystem = Player.FindComponentByClass<UDaySystemComponent>())
		{
			PlayerDaySystem->bHasValidSunTrace = bValidPlayerTrace;
			PlayerDaySystem->bSunTraceClear = bExposed;
		}

		const bool bReceivesSunlightDamage = bExposed && !bIsNight;
		UpdateSunlightDamage(Player, Now, bReceivesSunlightDamage, bReceivesSunlightDamage ? CameraLocation + Ray : FVector::ZeroVector);
	}
}

bool UDaySystemComponent::TracePlayer(const ATBPlayer& Player, const UDirectionalLightComponent& Sun, const FVector& Start, const FVector& Ray)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SunlightTrace), false, &Player);
	Params.AddIgnoredActor(Sun.GetOwner());

	const FVector End = Start + Ray;
	const bool bClear = !GetWorld()->LineTraceTestByChannel(Start, End, TraceChannel, Params);
	if (bDrawDebugTrace) MulticastDrawTrace(Start, End, bClear);
	return bClear;
}

void UDaySystemComponent::UpdateSunlightDamage(ATBPlayer& Player, double Now, bool bExposed, const FVector& SunOrigin)
{
	const TWeakObjectPtr<ATBPlayer> PlayerKey(&Player);
	if (!bEnableSunlightDamage || !SunlightDamageEffect || !bExposed
		|| !FMath::IsFinite(SunlightDamagePerSecond) || SunlightDamagePerSecond <= 0.0f)
	{
		NextSunlightDamageTimes.Remove(PlayerKey);
		return;
	}

	UAbilitySystemComponent* ASC = Player.GetAbilitySystemComponent();
	const FGameplayAttribute BloodAttribute = UTBAttributeSetBase::GetBloodAttribute();
	if (!IsValid(ASC) || ASC->GetAvatarActor() != &Player || !ASC->HasAttributeSetForAttribute(BloodAttribute)
		|| ASC->GetNumericAttribute(BloodAttribute) <= 0.0f
		|| ASC->HasMatchingGameplayTag(TBGameplayTags::State_Dead)
		|| ASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable))
	{
		NextSunlightDamageTimes.Remove(PlayerKey);
		return;
	}

	double& NextDamageTime = NextSunlightDamageTimes.FindOrAdd(PlayerKey,
		Now + FMath::Max(0.0f, SunlightExposureGracePeriod));
	if (Now < NextDamageTime) return;
	NextDamageTime = Now + 1.0;
	const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(
		SunlightDamageEffect, 1.0f, ASC->MakeEffectContext());
	if (Spec.IsValid())
	{
		Spec.Data->SetSetByCallerMagnitude(TBGameplayTags::Data_Damage, -SunlightDamagePerSecond);
		// 실제로 피해가 들어간 경우에만 피격 HUD·불 효과 표시 (Instant GE도 성공 시 true)
		if (ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).WasSuccessfullyApplied())
		{
			Player.ClientNotifySunlightDamage(SunOrigin);
		}
	}
}

void UDaySystemComponent::MulticastDrawTrace_Implementation(FVector Start, FVector End, bool bClear)
{
#if ENABLE_DRAW_DEBUG
	if (GetWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		DrawDebugLine(GetWorld(), Start, End, bClear ? FColor::Green : FColor::Red, false, FMath::Max(0.05f, TraceInterval) * 1.2f, 0, 2.0f);
	}
#endif
}

void UDaySystemComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDaySystemComponent, bSunTraceClear);
	DOREPLIFETIME(UDaySystemComponent, bHasValidSunTrace);
}

void UDaySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(TraceTimer);
	Super::EndPlay(EndPlayReason);
}
