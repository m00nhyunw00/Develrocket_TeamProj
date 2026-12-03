#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AttributeSet.h"
#include "GameplayTagContainer.h"
#include "UI/InGame/TBLeaderboardTypes.h"
#include "TBPlayerHUD.generated.h"

class UAbilitySystemComponent;
class UTBPlayerHUDWidget;
class UTBPauseMenuWidget;
class UTBMatchWaitWidget;
class UTBInteractionComponent;
class UTBLobbyReadyWidget;
class UTBLeaderboardWidget;
class UTBClassSelectWidget;
class UTBMatchTimerWidget;
class ATBPlayerState;
class UTBCharacterClassData;

struct FOnAttributeChangeData;

UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBPlayerHUD : public AHUD
{
	GENERATED_BODY()

public:
	void BindAbilitySystem(UAbilitySystemComponent* InASC);
	void UnbindAbilitySystem();

	UFUNCTION(BlueprintCallable, Category = "UI")
	void TogglePauseMenu();
	
	void BindInteraction(UTBInteractionComponent* InInteraction);
	void UnBindInteraction();
	
	void ShowLeaderboard();
	void HideLeaderboard();

	// 직업 선택 팝업 (로비가 아니면 위젯이 없어서 아무것도 안 함)
	void OpenClassSelect();

	// 피격 방향 표시 (맞은 본인 클라이언트에서 호출)
	void ShowDamageIndicator(const FVector& Origin, AActor* Source);

	// 태양빛 피해: 피격 방향 표시 + 체력 실루엣 불 효과 (맞은 본인 클라이언트에서 호출)
	void ShowSunlightDamage(const FVector& SunOrigin, AActor* Source);

	// 명중 피드백 (때린 본인 클라이언트에서 호출)
	void ShowHitMarker(bool bKilled, uint8 HitIndex);   // HitIndex: 근접 몇 번째 타 (0 = 구분 없음)

	// 컷신 동안 게임 HUD(체력·준비 목록·직업 선택 등)를 숨김 / 복구
	void SetCinematicMode(bool bCinematic);

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBPlayerHUDWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTBPlayerHUDWidget> HUDWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBPauseMenuWidget> PauseWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTBPauseMenuWidget> PauseWidget;
	
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBMatchWaitWidget> MatchWaitWidgetClass;

	// EndPlay에서 정리하려고 보관 (Seamless Travel은 뷰포트 위젯을 일괄 제거하지 않음)
	UPROPERTY(Transient)
	TObjectPtr<UTBMatchWaitWidget> MatchWaitWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBLobbyReadyWidget> LobbyReadyWidgetClass;
	
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBLeaderboardWidget> LeaderboardWidgetClass;
	
	UPROPERTY(Transient)
	TObjectPtr<UTBLeaderboardWidget> LeaderboardWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBClassSelectWidget> ClassSelectWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTBClassSelectWidget> ClassSelectWidget;
	
	UPROPERTY(EditDefaultsOnly, Category = "UI", meta=(ClampMin = "0.1", Units = "s"))
	float LeaderboardRefreshInterval = 0.5f;

	// 매치 시계 + 종료 카운트다운 (비우면 C++ 기본 위젯 사용)
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UTBMatchTimerWidget> MatchTimerWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTBMatchTimerWidget> MatchTimerWidget;

	UPROPERTY(Transient)
	TObjectPtr<UTBLobbyReadyWidget> LobbyReadyWidget;

private:
	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void RefreshResourceHUD();
	void RefreshPowerHUD();
	void HandleSkillCooldownTagChanged(const FGameplayTag Tag, int32 NewCount);
	void HandleAimingTagChanged(const FGameplayTag Tag, int32 NewCount);   // State.Aiming 붙음/떨어짐 → 조준선 교체
	void RefreshAimingHUD();                                                // 현재 조준 태그 상태를 위젯에 반영
	void HandleInvulnerableTagChanged(const FGameplayTag Tag, int32 NewCount);   // State.Invulnerable.Timed 붙음/떨어짐
	void RefreshInvulnerableHUD();                                          // 남은 무적 시간 → 아이콘, 끝나면 타이머 정지
	void RefreshSkillCooldownHUD();
	void HandleSkillActiveTagChanged(const FGameplayTag Tag, int32 NewCount);
	void RefreshSkillActiveHUD();  // ActiveTag(예: State.Empowered)가 붙은 슬롯만 아이콘 불꽃 표시
	void RefreshSkillBar();        // 직업 데이터 기준으로 슬롯·쿨다운 구독을 다시 만듦
	void UnbindSkillCooldowns();

	// 직업 데이터의 HUD 위젯 클래스로 교체 (지금과 같으면 아무것도 안 함)
	void ApplyClassHUDWidget(const UTBCharacterClassData* ClassData);

	// 위젯을 새로 만들 때 다시 적용해야 하는 상태 (강화 패널은 LevelManager가 있는 맵에서만)
	bool bShowPowerPanel = false;
	void NotifyShotFired();
	
	void HandleFocusedActorChanged(AActor* NewFocus);

	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	TWeakObjectPtr<ATBPlayerState> BoundPowerPlayerState;

	TArray<TPair<FGameplayAttribute, FDelegateHandle>> AttributeBindings;
	TArray<TPair<FGameplayTag, FDelegateHandle>> SkillCooldownBindings;
	TArray<TPair<FGameplayTag, FDelegateHandle>> SkillActiveBindings;   // 슬롯 순서와 같은 인덱스
	FTimerHandle SkillCooldownRefreshTimer;

	FDelegateHandle ShotFiredHandle;
	FDelegateHandle AimingTagHandle;
	FDelegateHandle InvulnerableTagHandle;
	FTimerHandle InvulnerableRefreshTimer;

	TWeakObjectPtr<UTBInteractionComponent> BoundInteraction; //캐릭터와 함께 사라질 수 있음
	FDelegateHandle FocusChangedHandle;
	
	// 컷신이 끝난 뒤 열 직업 선택 창 (컷신 시작 시 열려 있었거나, 매치 후 로비 복귀로 보류된 경우)
	bool bCinematicMode = false;
	bool bReopenClassSelectAfterCinematic = false;
	void OpenDeferredClassSelect();

	// 매치 후 복귀했는데 엔딩 컷신이 시작되지 않으면(1등 접속 끊김 등) 이 시간 뒤 직업 선택 창을 엶
	UPROPERTY(EditDefaultsOnly, Category = "UI", meta = (ClampMin = "1.0", Units = "s"))
	float ClassSelectFallbackDelay = 25.0f;
	FTimerHandle ClassSelectFallbackTimer;
	TArray<TPair<TWeakObjectPtr<UUserWidget>, ESlateVisibility>> CinematicHiddenWidgets;

	TArray<FTBLeaderboardRowData> BuildLeaderboardRows() const;
	void RefreshLeaderboard();
	FTimerHandle LeaderboardRefreshTimer;
	
};
