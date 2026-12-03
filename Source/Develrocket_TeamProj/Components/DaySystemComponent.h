#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Templates/SubclassOf.h"
#include "DaySystemComponent.generated.h"

class ADirectionalLight;
class ACityLayoutCoordinator;
class ATBPlayer;
class UDirectionalLightComponent;
class UGameplayEffect;

USTRUCT()
struct FDayCycleState
{
	GENERATED_BODY()

	UPROPERTY() FName LightName;
	UPROPERTY() FRotator InitialRotation = FRotator::ZeroRotator;
	UPROPERTY() float StartServerTime = 0.0f;
	UPROPERTY() float CycleSeconds = 60.0f;
	UPROPERTY() bool bInitialized = false;
};

// 서버에 하나만 생성되며 모든 클라이언트의 태양 방향을 동기화
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class DEVELROCKET_TEAMPROJ_API ADayCycleController : public AActor
{
	GENERATED_BODY()

public:
	// 해가 지거나 뜬 순간 (월드, 해가 떴는지) - 오디오 등 연출 쪽이 구독, 전용 서버에서는 방송 안 함
	DECLARE_MULTICAST_DELEGATE_TwoParams(FTBSunStateChanged, UWorld*, bool);
	static FTBSunStateChanged OnSunStateChanged;

	ADayCycleController();
	void InitializeCycle(ADirectionalLight* Light, float CycleSeconds);
	bool TryGetSunRotation(FRotator& OutRotation) const;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION() void OnRep_CycleState();
	void UpdateSunRotation();
	UPROPERTY(ReplicatedUsing=OnRep_CycleState) FDayCycleState CycleState;
	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> LocalLight;

	// 해가 지평선을 넘는 순간을 각 화면에서 회전값으로 판정해 방송
	void UpdateSunState();
	TOptional<bool> bLastSunUp;
};

// 레벨에서 플레이어의 태양광 노출과 피해를 관리합니다.
UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class DEVELROCKET_TEAMPROJ_API UDaySystemComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDaySystemComponent();
	bool TryGetDayNightDialAngle(float& OutAngle);

	// 서버에서 태양 액터를 지정하며, 소유 액터 자신은 충돌 검사에서 제외
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Day System")
	void SetDirectionalLight(ADirectionalLight* InLight);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Day System")
	void SetSunLightComponent(UDirectionalLightComponent* InLight);

	UFUNCTION(BlueprintPure, Category="Day System")
	bool IsSunTraceClear() const { return bSunTraceClear; }

	UFUNCTION(BlueprintPure, Category="Day System")
	bool HasValidSunTrace() const { return bHasValidSunTrace; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Day System")
	TObjectPtr<ADirectionalLight> DirectionalLight;

	UPROPERTY(EditAnywhere, Category="Day System", meta=(ClampMin="0.05", Units="s"))
	float TraceInterval = 0.2f;

	UPROPERTY(EditAnywhere, Category="Day System", meta=(ClampMin="1.0", Units="cm"))
	float TraceDistance = 100000.0f;

	UPROPERTY(EditAnywhere, Category="Day System")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, Category="Day System|Debug")
	bool bDrawDebugTrace = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Day System|Sunlight Damage")
	bool bEnableSunlightDamage = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Day System|Sunlight Damage")
	TSubclassOf<UGameplayEffect> SunlightDamageEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Day System|Sunlight Damage", meta=(ClampMin="0.0"))
	float SunlightDamagePerSecond = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Day System|Sunlight Damage", meta=(ClampMin="0.0", Units="s"))
	float SunlightExposureGracePeriod = 0.5f;

	// 현실 시간 기준 태양 한 바퀴에 걸리는 시간
	UPROPERTY(EditDefaultsOnly, Category="Day System|Sun", meta=(ClampMin="1.0", Units="s"))
	float FullCycleSeconds = 60.0f;

private:
	void TraceSunlight();
	TWeakObjectPtr<ACityLayoutCoordinator> DialCity;
	TWeakObjectPtr<ADayCycleController> DialCycleController;
	double NextDialSourceSearchTime = 0.0;
	void EnsureDayCycleController();
	UDirectionalLightComponent* ResolveSunLight(double Now);
	bool TracePlayer(const ATBPlayer& Player, const UDirectionalLightComponent& Sun, const FVector& Start, const FVector& Ray);
	// SunOrigin: 피해 HUD 방향 호가 가리킬 태양 쪽 월드 좌표 (노출 시에만 유효)
	void UpdateSunlightDamage(ATBPlayer& Player, double Now, bool bExposed, const FVector& SunOrigin);
	UDaySystemComponent* GetLevelDaySystem() const;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastDrawTrace(FVector Start, FVector End, bool bClear);

	UPROPERTY(Replicated)
	bool bSunTraceClear = false;

	UPROPERTY(Replicated)
	bool bHasValidSunTrace = false;

	TWeakObjectPtr<UDirectionalLightComponent> ExplicitSunLight;
	TWeakObjectPtr<UDirectionalLightComponent> CitySunLight;
	TWeakObjectPtr<ACityLayoutCoordinator> SunlightCity;
	double NextSunSearchTime = 0.0;
	double NextSunlightCitySearchTime = 0.0;
	TMap<TWeakObjectPtr<ATBPlayer>, double> NextSunlightDamageTimes;
	FTimerHandle TraceTimer;
};
