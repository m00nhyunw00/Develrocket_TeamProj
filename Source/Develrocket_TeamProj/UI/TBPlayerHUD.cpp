#include "UI/TBPlayerHUD.h"
#include "UI/TBInputMode.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TBAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/Player/TBGameplayAbility_Reload.h"
#include "AbilitySystem/Attributes/TBAttributeSetBase.h"
#include "AbilitySystem/Attributes/TBPlayerAttributeSet.h"
#include "Blueprint/UserWidget.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UI/Menu/TBPauseMenuWidget.h"
#include "UI/HUD/TBPlayerHUDWidget.h"
#include "UI/HUD/TBMatchTimerWidget.h"
#include "Framework/TBMatchResultSubsystem.h"
#include "Engine/GameInstance.h"
#include "UI/Menu/TBMatchWaitWidget.h"
#include "Framework/TBLevelManager.h"
#include "Kismet/GameplayStatics.h"
#include "Components/TBInteractionComponent.h"
#include "Interface/TBInteractInterface.h"
#include "UI/Menu/TBLobbyReadyWidget.h"
#include "UI/Menu/TBClassSelectWidget.h"
#include "Framework/TBLobbyManager.h"
#include "InGame/TBLeaderboardWidget.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "TBGameplayTags.h"
#include "Data/TBCharacterClassData.h"
#include "TimerManager.h"

namespace
{
    constexpr float SkillCooldownRefreshInterval = 0.1f;
    constexpr float InvulnerableRefreshInterval = 0.033f;   // 보호막 아이콘이 끊기지 않고 천천히 줄어들도록 초당 약 30번
}

void ATBPlayerHUD::BeginPlay()
{
    Super::BeginPlay();

    APlayerController* PC = GetOwningPlayerController();

    if (!PC || !PC->IsLocalController())
    {
        return;
    }

    // 게임 입력을 먼저 고정하고, 이후 생성되는 대기·직업 선택 UI가 필요 시 해제
    TBInputMode::SetGameOnly(PC);

    const bool bHasLevelManager = UGameplayStatics::GetActorOfClass(this, ATBLevelManager::StaticClass()) != nullptr;

    // HUD 생성
    if (HUDWidgetClass)
    {
        HUDWidget = CreateWidget<UTBPlayerHUDWidget>(PC, HUDWidgetClass);

        if (HUDWidget)
        {
            HUDWidget->AddToViewport();
            bShowPowerPanel = bHasLevelManager;     // 직업별 위젯으로 교체될 때도 다시 적용하기 위해 기억
            if (bShowPowerPanel)
            {
                HUDWidget->ShowPowerPanel();
            }
        }
    }

    // 일시정지 메뉴 생성
    if (PauseWidgetClass)
    {
        PauseWidget = CreateWidget<UTBPauseMenuWidget>(PC, PauseWidgetClass);

        if (PauseWidget)
        {
            PauseWidget->AddToViewport(10);
            PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    
    // 대기 화면 : LevelManager가 있는 맵 안에서만
    if (MatchWaitWidgetClass && bHasLevelManager)
    {
        MatchWaitWidget = CreateWidget<UTBMatchWaitWidget>(PC, MatchWaitWidgetClass);
        if (MatchWaitWidget)
        {
            MatchWaitWidget->AddToViewport(20);
        }
    }
    
    // 준비 목록 : LobbyManager가 있는 맵 안에서만
    if (LobbyReadyWidgetClass && UGameplayStatics::GetActorOfClass(this, ATBLobbyManager::StaticClass()))
    {
        LobbyReadyWidget = CreateWidget<UTBLobbyReadyWidget>(PC, LobbyReadyWidgetClass);
        if (LobbyReadyWidget)
        {
            LobbyReadyWidget->AddToViewport(5);
        }
    }

    // 직업 선택 : 로비에 들어오면 항상 먼저 띄움
    // (입장 직후 클라엔 LobbyManager 목록 복제가 아직 없을 수 있어 "미선택일 때만" 조건은 쓰지 않음)
    if (ClassSelectWidgetClass && UGameplayStatics::GetActorOfClass(this, ATBLobbyManager::StaticClass()))
    {
        ClassSelectWidget = CreateWidget<UTBClassSelectWidget>(PC, ClassSelectWidgetClass);
        if (ClassSelectWidget)
        {
            ClassSelectWidget->AddToViewport(15);

            // 매치를 끝내고 돌아온 경우: 엔딩 컷신이 먼저 나오므로 보류했다가 컷신이 끝나면 염 (SetCinematicMode(false))
            UTBMatchResultSubsystem* Results = GetGameInstance()->GetSubsystem<UTBMatchResultSubsystem>();
            if (Results && Results->ConsumeReturningFromMatch())
            {
                ClassSelectWidget->CloseSelect();
                bReopenClassSelectAfterCinematic = true;

                // 컷신이 재생되지 않는 경우(1등 접속 끊김 등) 대비: 일정 시간 안에 컷신이 시작되지 않으면 그냥 염
                GetWorldTimerManager().SetTimer(ClassSelectFallbackTimer, this, &ThisClass::OpenDeferredClassSelect,
                    ClassSelectFallbackDelay, false);
            }
            else
            {
                ClassSelectWidget->OpenSelect();
            }
        }
    }

    // 이미 준비된 PlayerState가 있으면 GAS 연결
    ATBPlayerState* PS = PC->GetPlayerState<ATBPlayerState>();

    if (!PS && PC->GetPawn())
    {
        PS = PC->GetPawn()->GetPlayerState<ATBPlayerState>();
    }

    if (PS)
    {
        BindAbilitySystem(PS->GetAbilitySystemComponent());
    }
    
    if (bHasLevelManager)
    {
        LeaderboardWidget = CreateWidget<UTBLeaderboardWidget>(
            PC, LeaderboardWidgetClass ? LeaderboardWidgetClass.Get() : UTBLeaderboardWidget::StaticClass());
        if (LeaderboardWidget)
        {
            LeaderboardWidget->AddToViewport(8);
            LeaderboardWidget->SetVisibility(ESlateVisibility::Collapsed);
        }

        // 매치 시계 : 전장(LevelManager가 있는 맵)에서만. 매치 시작 전에는 위젯이 스스로 숨김
        MatchTimerWidget = CreateWidget<UTBMatchTimerWidget>(
            PC, MatchTimerWidgetClass ? MatchTimerWidgetClass.Get() : UTBMatchTimerWidget::StaticClass());
        if (MatchTimerWidget)
        {
            MatchTimerWidget->AddToViewport(7);
        }
    }
}

void ATBPlayerHUD::SetCinematicMode(bool bCinematic)
{
    if (bCinematicMode == bCinematic)
    {
        return;
    }
    bCinematicMode = bCinematic;

    // 숨기기 전 표시 상태를 저장해 두었다가 그대로 복구
    if (bCinematic)
    {
        CinematicHiddenWidgets.Reset();
        for (UUserWidget* Widget : TArray<UUserWidget*>{ HUDWidget, LobbyReadyWidget, MatchTimerWidget })
        {
            if (Widget)
            {
                CinematicHiddenWidgets.Emplace(Widget, Widget->GetVisibility());
                Widget->SetVisibility(ESlateVisibility::Collapsed);
            }
        }
    }
    else
    {
        for (const TPair<TWeakObjectPtr<UUserWidget>, ESlateVisibility>& Entry : CinematicHiddenWidgets)
        {
            if (UUserWidget* Widget = Entry.Key.Get())
            {
                Widget->SetVisibility(Entry.Value);
            }
        }
        CinematicHiddenWidgets.Reset();
    }

    // 직업 선택 창은 UI 전용 입력 모드를 잡고 있어서 닫기/열기 함수로 입력까지 같이 정리
    if (bCinematic)
    {
        // 매치 후 복귀로 보류 중이었거나, 지금 열려 있었으면 컷신이 끝난 뒤 다시 엶
        GetWorldTimerManager().ClearTimer(ClassSelectFallbackTimer);
        const bool bWasOpen = ClassSelectWidget && ClassSelectWidget->IsVisible();
        bReopenClassSelectAfterCinematic = bReopenClassSelectAfterCinematic || bWasOpen;
        if (bWasOpen)
        {
            ClassSelectWidget->CloseSelect();
        }
        HideLeaderboard();

        // 컷신 중에는 상호작용 프롬프트 표시 안 함 (HandleFocusedActorChanged에서도 막음)
        if (HUDWidget)
        {
            HUDWidget->HideInteractPrompt();
        }
    }
    else
    {
        OpenDeferredClassSelect();

        // 컷신 동안 막아 둔 프롬프트를 현재 바라보는 대상 기준으로 다시 표시
        if (const UTBInteractionComponent* Interaction = BoundInteraction.Get())
        {
            HandleFocusedActorChanged(Interaction->GetFocusedActor());
        }
    }
}

void ATBPlayerHUD::OpenDeferredClassSelect()
{
    GetWorldTimerManager().ClearTimer(ClassSelectFallbackTimer);
    if (bReopenClassSelectAfterCinematic && ClassSelectWidget && !bCinematicMode)
    {
        bReopenClassSelectAfterCinematic = false;
        ClassSelectWidget->OpenSelect();
    }
}

TArray<FTBLeaderboardRowData> ATBPlayerHUD::BuildLeaderboardRows() const
{
    TArray<FTBLeaderboardRowData> Rows;
    const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
    if (!GS) return Rows;

    // HUD를 소유한 로컬 PC의 PlayerState = "나"
    const APlayerController* OwningPC = GetOwningPlayerController();
    const APlayerState* LocalPS = OwningPC ? OwningPC->PlayerState.Get() : nullptr;

    for (const APlayerState* PS : GS->PlayerArray)
    {
        if (!IsValid(PS) || PS->IsInactive()) continue; // 접속이 끊긴 플레이어 제외

        FTBLeaderboardRowData& Row = Rows.AddDefaulted_GetRef();
        Row.PlayerName = FText::FromString(PS->GetPlayerName());
        Row.PingMs = FMath::RoundToInt(PS->GetPingInMilliseconds());
        Row.bIsLocalPlayer = (PS == LocalPS);

        if (const ATBPlayerState* TBPlayerState = Cast<ATBPlayerState>(PS))
        {
            const FTBMatchStats& Stats = TBPlayerState->GetMatchStats();
            Row.Kills = Stats.Kills;
            Row.Deaths = Stats.Deaths;
            Row.Score = Stats.MatchScore;
        }
    }

    // 점수와 킬이 같으면 사망 수가 적은 플레이어를 먼저 표시
    // 승자 판정(LevelManager)과 같은 기준 사용 → 리더보드 1위 = 승자
    Rows.StableSort([](const FTBLeaderboardRowData& A, const FTBLeaderboardRowData& B)
    {
        FTBMatchStats StatsA;
        StatsA.MatchScore = A.Score;
        StatsA.Kills = A.Kills;
        StatsA.Deaths = A.Deaths;

        FTBMatchStats StatsB;
        StatsB.MatchScore = B.Score;
        StatsB.Kills = B.Kills;
        StatsB.Deaths = B.Deaths;

        return StatsA.RanksAbove(StatsB);
    });

    for (int32 Index = 0; Index < Rows.Num(); ++Index)
    {
        Rows[Index].Rank = Index + 1;
    }

    return Rows;
}

void ATBPlayerHUD::BindAbilitySystem(UAbilitySystemComponent* InASC)
{
    if (!HUDWidget || !IsValid(InASC))
    {
        return;
    }

    if (!InASC->GetSet<UTBPlayerAttributeSet>())
    {
        return;
    }

    // 같은 ASC에 중복 연결 방지
    if (BoundASC.Get() == InASC)
    {
        RefreshResourceHUD();
        RefreshPowerHUD();
        RefreshSkillBar();
        return;
    }

    UnbindAbilitySystem();
    BoundASC = InASC;
    if (ATBPlayerState* PlayerState = Cast<ATBPlayerState>(InASC->GetOwner()))
    {
        BoundPowerPlayerState = PlayerState;
        PlayerState->OnPowerPointsChanged.AddUObject(this, &ThisClass::RefreshPowerHUD);
        // 로비에서 직업이 바뀌어도 ASC는 그대로라서 이벤트로 스킬바를 다시 채움
        PlayerState->OnClassDataChangedEvent.AddUObject(this, &ThisClass::RefreshSkillBar);
    }
    
    // 체력 및 탄약 속성 구독
    const FGameplayAttribute Attributes[] =
    {
        // 공통 체력 속성
        UTBAttributeSetBase::GetBloodAttribute(),
        UTBAttributeSetBase::GetMaxBloodAttribute(),

        // 플레이어 전용 탄약 속성
        UTBPlayerAttributeSet::GetLoadedBloodAttribute(),
        UTBPlayerAttributeSet::GetMaxLoadedBloodAttribute(),
        UTBPlayerAttributeSet::GetAmmoAtLastReloadAttribute()
    };

    for (const FGameplayAttribute& Attribute : Attributes)
    {
        FDelegateHandle Handle = InASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ATBPlayerHUD::HandleAttributeChanged);

        AttributeBindings.Emplace(Attribute, Handle);
    }

    // 직업 데이터의 스킬 목록대로 슬롯 생성 + 쿨다운 태그 구독
    RefreshSkillBar();

    // 기본 공격 발사 이벤트 구독
    if (UTBAbilitySystemComponent* ASC = Cast<UTBAbilitySystemComponent>(InASC))
    {
        ShotFiredHandle = ASC->OnPrimaryShotFired.AddUObject(this, &ATBPlayerHUD::NotifyShotFired);
    }

    // 우클릭 조준 GA가 붙이는 State.Aiming 태그로 조준선 교체 (GA·캐릭터는 HUD를 몰라도 됨)
    AimingTagHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Aiming, EGameplayTagEventType::NewOrRemoved)
        .AddUObject(this, &ThisClass::HandleAimingTagChanged);

    // 시간제 무적(매치 시작·부활)만 표시. 몽타주 무적은 부모 태그만 붙여서 여기에 걸리지 않음
    InvulnerableTagHandle = InASC->RegisterGameplayTagEvent(TBGameplayTags::State_Invulnerable_Timed, EGameplayTagEventType::NewOrRemoved)
        .AddUObject(this, &ThisClass::HandleInvulnerableTagChanged);

    // 연결 직후 현재 값 표시
    RefreshResourceHUD();
    RefreshPowerHUD();
    RefreshAimingHUD();
    RefreshInvulnerableHUD();   // 바인딩 시점에 이미 무적일 수 있음 (부활 직후)
}

void ATBPlayerHUD::HandleInvulnerableTagChanged(const FGameplayTag, int32)
{
    RefreshInvulnerableHUD();
}

void ATBPlayerHUD::RefreshInvulnerableHUD()
{
    float Remaining = 0.0f;
    float Duration = 0.0f;

    UAbilitySystemComponent* ASC = BoundASC.Get();
    if (ASC && ASC->HasMatchingGameplayTag(TBGameplayTags::State_Invulnerable_Timed))
    {
        // 여러 개가 겹치면 가장 오래 남은 무적 기준
        const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(
            FGameplayTagContainer(TBGameplayTags::State_Invulnerable_Timed));
        for (const TPair<float, float>& Effect : ASC->GetActiveEffectsTimeRemainingAndDuration(Query))
        {
            if (Effect.Key > Remaining)
            {
                Remaining = Effect.Key;
                Duration = Effect.Value;
            }
        }
    }

    if (HUDWidget)
    {
        HUDWidget->SetInvulnerableRemaining(Remaining, Duration);
    }

    FTimerManager& Timers = GetWorldTimerManager();
    if (Remaining <= 0.0f)
    {
        Timers.ClearTimer(InvulnerableRefreshTimer);
    }
    else if (!Timers.IsTimerActive(InvulnerableRefreshTimer))
    {
        Timers.SetTimer(InvulnerableRefreshTimer, this, &ThisClass::RefreshInvulnerableHUD, InvulnerableRefreshInterval, true);
    }
}

void ATBPlayerHUD::HandleAimingTagChanged(const FGameplayTag, int32 NewCount)
{
    if (HUDWidget)
    {
        HUDWidget->SetAiming(NewCount > 0);
    }
}

void ATBPlayerHUD::RefreshAimingHUD()
{
    if (const UAbilitySystemComponent* ASC = BoundASC.Get(); ASC && HUDWidget)
    {
        HUDWidget->SetAiming(ASC->HasMatchingGameplayTag(TBGameplayTags::State_Aiming));
    }
}

void ATBPlayerHUD::HandleAttributeChanged(const FOnAttributeChangeData& Data)
{
    RefreshResourceHUD();
}

void ATBPlayerHUD::HandleSkillCooldownTagChanged(const FGameplayTag, int32)
{
    RefreshSkillCooldownHUD();
}

void ATBPlayerHUD::HandleSkillActiveTagChanged(const FGameplayTag, int32)
{
    RefreshSkillActiveHUD();
}

void ATBPlayerHUD::RefreshSkillActiveHUD()
{
    const UAbilitySystemComponent* ASC = BoundASC.Get();
    if (!ASC || !HUDWidget)
    {
        return;
    }

    // 서버 전용 GA라도 강화 GE가 부여한 태그는 소유 클라이언트에 복제되므로 태그로 켜짐/꺼짐 판단
    for (int32 Index = 0; Index < SkillActiveBindings.Num(); ++Index)
    {
        const FGameplayTag Tag = SkillActiveBindings[Index].Key;
        HUDWidget->SetSkillActive(Index, Tag.IsValid() && ASC->HasMatchingGameplayTag(Tag));
    }
}

void ATBPlayerHUD::UnbindSkillCooldowns()
{
    if (UAbilitySystemComponent* ASC = BoundASC.Get())
    {
        for (const auto& Binding : SkillCooldownBindings)
        {
            if (Binding.Key.IsValid())
            {
                ASC->UnregisterGameplayTagEvent(Binding.Value, Binding.Key, EGameplayTagEventType::NewOrRemoved);
            }
        }
        for (const auto& Binding : SkillActiveBindings)
        {
            if (Binding.Key.IsValid())
            {
                ASC->UnregisterGameplayTagEvent(Binding.Value, Binding.Key, EGameplayTagEventType::NewOrRemoved);
            }
        }
    }

    if (HUDWidget)
    {
        for (int32 Index = 0; Index < SkillCooldownBindings.Num(); ++Index)
        {
            HUDWidget->SetSkillCooldownRemaining(Index, 0.0f);
        }
        for (int32 Index = 0; Index < SkillActiveBindings.Num(); ++Index)
        {
            HUDWidget->SetSkillActive(Index, false);
        }
    }

    SkillCooldownBindings.Reset();
    SkillActiveBindings.Reset();
    GetWorldTimerManager().ClearTimer(SkillCooldownRefreshTimer);
}

void ATBPlayerHUD::ApplyClassHUDWidget(const UTBCharacterClassData* ClassData)
{
    APlayerController* PC = GetOwningPlayerController();
    if (!PC || !PC->IsLocalController())
    {
        return;
    }

    const TSubclassOf<UTBPlayerHUDWidget> DesiredClass =
        (ClassData && ClassData->HUDWidgetClass) ? ClassData->HUDWidgetClass : HUDWidgetClass;
    if (!DesiredClass || (HUDWidget && HUDWidget->GetClass() == DesiredClass))
    {
        return;
    }

    UTBPlayerHUDWidget* NewWidget = CreateWidget<UTBPlayerHUDWidget>(PC, DesiredClass);
    if (!NewWidget)
    {
        return;
    }

    if (UTBPlayerHUDWidget* OldWidget = HUDWidget)
    {
        // 컷신 중 교체되면 복구 목록도 새 위젯으로 넘김
        for (TPair<TWeakObjectPtr<UUserWidget>, ESlateVisibility>& Entry : CinematicHiddenWidgets)
        {
            if (Entry.Key.Get() == OldWidget)
            {
                Entry.Key = NewWidget;
            }
        }
        OldWidget->RemoveFromParent();
    }

    HUDWidget = NewWidget;
    HUDWidget->AddToViewport();
    HUDWidget->HideInteractPrompt();
    if (bShowPowerPanel)
    {
        HUDWidget->ShowPowerPanel();
    }
    if (bCinematicMode)
    {
        HUDWidget->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void ATBPlayerHUD::RefreshSkillBar()
{
    UnbindSkillCooldowns();

    UAbilitySystemComponent* ASC = BoundASC.Get();
    const ATBPlayerState* PlayerState = BoundPowerPlayerState.Get();
    const UTBCharacterClassData* ClassData = PlayerState ? PlayerState->GetClassData() : nullptr;

    // 직업이 바뀌면 HUD 위젯(탄약·조준점 등)부터 직업별로 교체하고, 새 위젯에 체력·탄약·강화 수치를 다시 채움
    const UTBPlayerHUDWidget* PreviousWidget = HUDWidget;
    ApplyClassHUDWidget(ClassData);
    if (HUDWidget && HUDWidget != PreviousWidget)
    {
        RefreshResourceHUD();
        RefreshPowerHUD();
        RefreshAimingHUD();     // 조준 중 직업 HUD가 바뀌어도 새 위젯에 조준선 상태 반영
        RefreshInvulnerableHUD();   // 무적 중 HUD가 바뀌어도 새 위젯에 아이콘 이어서 표시
    }

    if (!HUDWidget)
    {
        return;
    }

    // 직업 데이터가 아직 복제 전이면 비워 두고, OnClassDataChangedEvent 때 다시 채움
    if (!ASC || !ClassData)
    {
        HUDWidget->SetSkills(TArray<FTBSkillUIInfo>());
        return;
    }

    HUDWidget->SetSkills(ClassData->Skills);

    // 배열 순서 = 슬롯 순서. 태그가 비어도 자리는 채워 인덱스를 맞춤
    for (const FTBSkillUIInfo& Skill : ClassData->Skills)
    {
        FDelegateHandle Handle;
        if (Skill.CooldownTag.IsValid())
        {
            Handle = ASC->RegisterGameplayTagEvent(Skill.CooldownTag, EGameplayTagEventType::NewOrRemoved)
                .AddUObject(this, &ThisClass::HandleSkillCooldownTagChanged);
        }
        SkillCooldownBindings.Emplace(Skill.CooldownTag, Handle);

        FDelegateHandle ActiveHandle;
        if (Skill.ActiveTag.IsValid())
        {
            ActiveHandle = ASC->RegisterGameplayTagEvent(Skill.ActiveTag, EGameplayTagEventType::NewOrRemoved)
                .AddUObject(this, &ThisClass::HandleSkillActiveTagChanged);
        }
        SkillActiveBindings.Emplace(Skill.ActiveTag, ActiveHandle);
    }

    RefreshSkillCooldownHUD();
    RefreshSkillActiveHUD();
}

void ATBPlayerHUD::RefreshSkillCooldownHUD()
{
    UAbilitySystemComponent* ASC = BoundASC.Get();
    if (!ASC || !HUDWidget)
    {
        GetWorldTimerManager().ClearTimer(SkillCooldownRefreshTimer);
        return;
    }

    bool bHasActiveCooldown = false;
    for (int32 Index = 0; Index < SkillCooldownBindings.Num(); ++Index)
    {
        const FGameplayTag Tag = SkillCooldownBindings[Index].Key;
        float Remaining = 0.0f;
        if (ASC->HasMatchingGameplayTag(Tag))
        {
            bHasActiveCooldown = true;
            const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag));
            for (const float EffectRemaining : ASC->GetActiveEffectsTimeRemaining(Query))
            {
                Remaining = FMath::Max(Remaining, EffectRemaining);
            }
        }
        HUDWidget->SetSkillCooldownRemaining(Index, Remaining);
    }

    FTimerManager& Timers = GetWorldTimerManager();
    if (!bHasActiveCooldown)
    {
        Timers.ClearTimer(SkillCooldownRefreshTimer);
    }
    else if (!Timers.IsTimerActive(SkillCooldownRefreshTimer))
    {
        Timers.SetTimer(SkillCooldownRefreshTimer, this, &ThisClass::RefreshSkillCooldownHUD, SkillCooldownRefreshInterval, true);
    }
}

void ATBPlayerHUD::RefreshResourceHUD()
{
    UAbilitySystemComponent* ASC = BoundASC.Get();

    if (!ASC || !HUDWidget)
    {
        return;
    }

    const UTBPlayerAttributeSet* Attributes = ASC->GetSet<UTBPlayerAttributeSet>();

    if (!Attributes)
    {
        return;
    }

    // 실제 체력 표시
    HUDWidget->SetHealth(Attributes->GetBlood(), Attributes->GetMaxBlood());

    // 부여된 재장전 어빌리티의 발당 비용으로 표시 갱신 (로비면 혈액 무시, 재장전 어빌리티와 같은 판정)
    const bool bLobby = ASC->HasMatchingGameplayTag(TBGameplayTags::State_Lobby);
    const bool bCanReload = ASC->GetActivatableAbilities().ContainsByPredicate(
        [Attributes, bLobby](const FGameplayAbilitySpec& Spec)
        {
            const auto* Reload = Cast<UTBGameplayAbility_Reload>(Spec.Ability);
            return Reload && Reload->GetReloadableRounds(*Attributes, bLobby) > 0;
        });

    // 현재 잔탄 / 마지막 재장전 완료 당시 잔탄
    HUDWidget->SetAmmo(
        FMath::RoundToInt(Attributes->GetLoadedBlood()),
        FMath::RoundToInt(Attributes->GetAmmoAtLastReload()),
        FMath::RoundToInt(Attributes->GetMaxLoadedBlood()),
        bCanReload);
}

void ATBPlayerHUD::RefreshPowerHUD()
{
    if (const ATBPlayerState* PlayerState = BoundPowerPlayerState.Get(); PlayerState && HUDWidget)
    {
        HUDWidget->SetPowerGaugeRatio(PlayerState->GetPowerGaugeRatio());
    }
}

void ATBPlayerHUD::NotifyShotFired()
{
    if (HUDWidget)
    {
        HUDWidget->NotifyShotFired();
    }
}

void ATBPlayerHUD::ShowDamageIndicator(const FVector& Origin, AActor* Source)
{
    if (HUDWidget)
    {
        HUDWidget->AddDamageIndicator(Origin, Source);
    }
}

void ATBPlayerHUD::ShowSunlightDamage(const FVector& SunOrigin, AActor* Source)
{
    if (HUDWidget)
    {
        HUDWidget->AddSunlightDamage(SunOrigin, Source);
    }
}

void ATBPlayerHUD::ShowHitMarker(bool bKilled, uint8 HitIndex)
{
    if (HUDWidget)
    {
        HUDWidget->SetShowHitMarker(bKilled, HitIndex);
    }
}

void ATBPlayerHUD::HandleFocusedActorChanged(AActor* NewFocus)
{
    if (!HUDWidget)
    {
        return;
    }

    // 컷신 중에는 표시하지 않음 (끝나면 SetCinematicMode(false)에서 다시 확인)
    if (bCinematicMode)
    {
        HUDWidget->HideInteractPrompt();
        return;
    }

    if (NewFocus && NewFocus->Implements<UTBInteractInterface>())
    {
        const FText Prompt = ITBInteractInterface::Execute_GetInteractPrompt(NewFocus);
        HUDWidget->ShowInteractPrompt(FText::FromString(TEXT("C")), Prompt);
    }
    else
    {
        HUDWidget->HideInteractPrompt();
    }
}

void ATBPlayerHUD::RefreshLeaderboard()
{
    if (LeaderboardWidget) LeaderboardWidget->SetLeaderboardRows(BuildLeaderboardRows());
}

void ATBPlayerHUD::UnbindAbilitySystem()
{
    // ASC가 살아 있을 때 먼저 쿨다운 구독 해제
    UnbindSkillCooldowns();

    if (ATBPlayerState* PlayerState = BoundPowerPlayerState.Get())
    {
        PlayerState->OnPowerPointsChanged.RemoveAll(this);
        PlayerState->OnClassDataChangedEvent.RemoveAll(this);
    }
    BoundPowerPlayerState.Reset();

    if (UAbilitySystemComponent* ASC = BoundASC.Get())
    {
        for (const auto& Binding : AttributeBindings)
        {
            ASC->GetGameplayAttributeValueChangeDelegate(Binding.Key).Remove(Binding.Value);
        }

        if (UTBAbilitySystemComponent* TBASC = Cast<UTBAbilitySystemComponent>(ASC))
        {
            TBASC->OnPrimaryShotFired.Remove(ShotFiredHandle);
        }

        if (AimingTagHandle.IsValid())
        {
            ASC->UnregisterGameplayTagEvent(AimingTagHandle, TBGameplayTags::State_Aiming, EGameplayTagEventType::NewOrRemoved);
        }

        if (InvulnerableTagHandle.IsValid())
        {
            ASC->UnregisterGameplayTagEvent(InvulnerableTagHandle, TBGameplayTags::State_Invulnerable_Timed, EGameplayTagEventType::NewOrRemoved);
        }
    }

    GetWorldTimerManager().ClearTimer(InvulnerableRefreshTimer);
    if (HUDWidget)
    {
        HUDWidget->SetInvulnerableRemaining(0.0f, 0.0f);
    }

    AttributeBindings.Reset();
    ShotFiredHandle.Reset();
    AimingTagHandle.Reset();
    InvulnerableTagHandle.Reset();
    BoundASC.Reset();
}

void ATBPlayerHUD::TogglePauseMenu()
{
    if (!PauseWidget)
    {
        return;
    }

    if (PauseWidget->IsVisible())
    {
        PauseWidget->ClosePauseMenu();
    }
    else
    {
        HideLeaderboard();
        PauseWidget->OpenPauseMenu();
    }
}

void ATBPlayerHUD::OpenClassSelect()
{
    if (!ClassSelectWidget)
    {
        return;
    }

    HideLeaderboard();
    ClassSelectWidget->OpenSelect();
}

void ATBPlayerHUD::BindInteraction(UTBInteractionComponent* InInteraction)
{
    if (!HUDWidget || !IsValid(InInteraction) || BoundInteraction.Get() == InInteraction)
    {
        return;
    }
    
    UnBindInteraction();
    BoundInteraction = InInteraction;
    
    FocusChangedHandle = InInteraction->OnFocusedActorChanged.AddUObject(this, &ATBPlayerHUD::HandleFocusedActorChanged);
    
    HandleFocusedActorChanged(InInteraction->GetFocusedActor());
}

void ATBPlayerHUD::UnBindInteraction()
{
    if (UTBInteractionComponent* Interaction = BoundInteraction.Get())
    {
        Interaction->OnFocusedActorChanged.Remove(FocusChangedHandle);
    }
    
    FocusChangedHandle.Reset();
    BoundInteraction.Reset();
    
    if (HUDWidget)
    {
        HUDWidget->HideInteractPrompt();
    }
}

void ATBPlayerHUD::ShowLeaderboard()
{
    if (!LeaderboardWidget) return;
    RefreshLeaderboard();
    LeaderboardWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    GetWorldTimerManager().SetTimer(LeaderboardRefreshTimer, this, &ThisClass::RefreshLeaderboard, LeaderboardRefreshInterval, true);
}

void ATBPlayerHUD::HideLeaderboard()
{
    GetWorldTimerManager().ClearTimer(LeaderboardRefreshTimer);
    if (LeaderboardWidget) LeaderboardWidget->SetVisibility(ESlateVisibility::Collapsed);
}




void ATBPlayerHUD::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    UnbindAbilitySystem();
    UnBindInteraction();

    if (HUDWidget)
    {
        HUDWidget->RemoveFromParent();
    }

    if (PauseWidget)
    {
        PauseWidget->RemoveFromParent();
    }
    
    if (LeaderboardWidget)
    {
        GetWorldTimerManager().ClearTimer(LeaderboardRefreshTimer);
        LeaderboardWidget->RemoveFromParent();
    }

    // Seamless Travel은 LoadMap처럼 뷰포트 위젯을 일괄 제거하지 않고, 이전 PC·HUD를 새 맵까지 데려감
    // → HUD가 사라질 때(새 PC로 교체) 나머지 위젯도 직접 정리해 로비 UI가 전장에 남지 않게 함
    if (MatchWaitWidget)
    {
        MatchWaitWidget->RemoveFromParent();
    }

    if (LobbyReadyWidget)
    {
        LobbyReadyWidget->RemoveFromParent();
    }

    if (ClassSelectWidget)
    {
        ClassSelectWidget->RemoveFromParent();
    }

    if (MatchTimerWidget)
    {
        MatchTimerWidget->RemoveFromParent();
    }

    Super::EndPlay(EndPlayReason);
}
