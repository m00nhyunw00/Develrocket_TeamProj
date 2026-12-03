#include "UI/TBInputMode.h"

#include "Character/Player/TBPlayer.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericWindow.h"
#include "GenericPlatform/ICursor.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

#if PLATFORM_WINDOWS
#include "Microsoft/WindowsHWrapper.h"
#endif

namespace
{
    UGameViewportClient* GetLocalViewport(APlayerController* PlayerController)
    {
        const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
        return LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    }

    struct FGameplayMouseState
    {
        TWeakPtr<SWidget> FocusWidget;
        bool bNeedsCentering = true;
    };
    TMap<TWeakObjectPtr<APlayerController>, FGameplayMouseState> GameplayControllers;
    TWeakObjectPtr<APlayerController> CenterLockController;
    FDelegateHandle MouseTickHandle;
    FDelegateHandle ActivationHandle;
    FDelegateHandle ShutdownHandle;
    bool bOwnsCenterLock = false;

    void ReleaseCenterLock()
    {
        if (bOwnsCenterLock && FSlateApplication::IsInitialized())
        {
            if (const TSharedPtr<ICursor> Cursor = FSlateApplication::Get().GetPlatformCursor()) Cursor->Lock(nullptr);
        }
        bOwnsCenterLock = false;
        CenterLockController.Reset();
    }

    void MaintainGameplayMouse(float)
    {
        if (!FSlateApplication::IsInitialized()) return;
        FSlateApplication& SlateApp = FSlateApplication::Get();
        // 여러 PIE 창 중 실제 전면 게임 창의 로컬 컨트롤러만 처리
        APlayerController* PC = nullptr;
        FGameplayMouseState* State = nullptr;
        for (auto It = GameplayControllers.CreateIterator(); It; ++It)
        {
            APlayerController* Candidate = It.Key().Get();
            if (!Candidate || !Candidate->GetWorld() || !Candidate->GetWorld()->IsGameWorld())
            {
                It.RemoveCurrent();
                continue;
            }
            UGameViewportClient* CandidateViewport = GetLocalViewport(Candidate);
            const TSharedPtr<SViewport> CandidateWidget = CandidateViewport ? CandidateViewport->GetGameViewportWidget() : nullptr;
            const TSharedPtr<SWindow> CandidateWindow = CandidateWidget ? SlateApp.FindWidgetWindow(CandidateWidget.ToSharedRef()) : nullptr;
            const TSharedPtr<FGenericWindow> CandidateNativeWindow = CandidateWindow ? CandidateWindow->GetNativeWindow() : nullptr;
            if (CandidateNativeWindow && CandidateNativeWindow->IsForegroundWindow())
            {
                PC = Candidate;
                State = &It.Value();
                break;
            }
            It.Value().bNeedsCentering = true;
        }
        UGameViewportClient* Viewport = GetLocalViewport(PC);
        const TSharedPtr<SViewport> ViewportWidget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
        const TSharedPtr<SWidget> FocusWidget = State ? State->FocusWidget.Pin() : nullptr;
        const TSharedPtr<SWindow> Window = ViewportWidget ? SlateApp.FindWidgetWindow(ViewportWidget.ToSharedRef()) : nullptr;
        const TSharedPtr<FGenericWindow> NativeWindow = Window ? Window->GetNativeWindow() : nullptr;

        // 메뉴·다른 창·Shift+F1으로 넘긴 포커스는 강제로 되찾지 않음
        const bool bGameplayFocus = ViewportWidget && (ViewportWidget->HasKeyboardFocus()
            || ViewportWidget->HasFocusedDescendants()
            || (FocusWidget && (FocusWidget->HasKeyboardFocus() || FocusWidget->HasFocusedDescendants())));
        if (!PC || !PC->IsLocalController() || !PC->GetWorld() || !PC->GetWorld()->IsGameWorld()
            || PC->bShowMouseCursor || !Viewport || Viewport->IgnoreInput()
            || Viewport->GetMouseCaptureMode() != EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown
            || !SlateApp.IsActive() || !NativeWindow || !NativeWindow->IsForegroundWindow()
            || !bGameplayFocus || SlateApp.GetActiveModalWindow() || SlateApp.IsDragDropping())
        {
            ReleaseCenterLock();
            if (State) State->bNeedsCentering = true;
            return;
        }
        if (bOwnsCenterLock && CenterLockController.Get() != PC) ReleaseCenterLock();

        const FSlateRect Bounds = ViewportWidget->GetCachedGeometry().GetLayoutBoundingRect();
        if (Bounds.GetSize().X <= 1.0f || Bounds.GetSize().Y <= 1.0f) return;

        if (!ViewportWidget->HasMouseCapture() || !SlateApp.IsUsingHighPrecisionMouseMovment())
        {
            ReleaseCenterLock();
            FWidgetPath ViewportPath;
            if (!SlateApp.GeneratePathToWidgetUnchecked(ViewportWidget.ToSharedRef(), ViewportPath)) return;
            // 포커스 전환이 끝난 뒤 별도 Reply로 캡처와 상대 이동 복구
            const FReply Reply = FReply::Handled().UseHighPrecisionMouseMovement(ViewportWidget.ToSharedRef())
                .LockMouseToWidget(ViewportWidget.ToSharedRef());
            SlateApp.ProcessReply(ViewportPath, Reply, nullptr, nullptr);
            State->bNeedsCentering = true;
        }
        if (!ViewportWidget->HasMouseCapture() || !SlateApp.IsUsingHighPrecisionMouseMovment()) return;

        if (State->bNeedsCentering)
        {
            int32 Width = 0;
            int32 Height = 0;
            PC->GetViewportSize(Width, Height);
            PC->SetMouseLocation(Width / 2, Height / 2);
            State->bNeedsCentering = false;
        }

#if PLATFORM_WINDOWS
        // 상대 입력은 계속 수신하되 실제 커서는 중앙 한 픽셀에 고정
        // 원격 데스크톱의 절대 좌표 입력은 엔진의 뷰포트 제한 방식 유지
        if (!FPlatformMisc::IsRemoteSession())
        {
            if (const TSharedPtr<ICursor> Cursor = SlateApp.GetPlatformCursor())
            {
                FVector2D Center = Bounds.GetCenter();
                if (SlateApp.GetTransformFullscreenMouseInput() && !GIsEditor && NativeWindow->GetWindowMode() == EWindowMode::Fullscreen)
                {
                    Center = Window->GetFullScreenInfo().GetCenter();
                }
                const LONG X = FMath::RoundToInt(Center.X);
                const LONG Y = FMath::RoundToInt(Center.Y);
                const RECT CenterBounds = { X, Y, X + 1, Y + 1 };
                Cursor->Lock(&CenterBounds);
                bOwnsCenterLock = true;
                CenterLockController = PC;
            }
        }
#endif
    }

    void CaptureGameplayMouse(APlayerController* PlayerController, const TSharedPtr<SWidget>& FocusWidget = nullptr)
    {
        if (UGameViewportClient* Viewport = GetLocalViewport(PlayerController))
        {
            // 입력 모드가 변경한 기본 캡처 정책을 게임용 영구 캡처로 확정
            Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
            Viewport->SetMouseLockMode(EMouseLockMode::LockAlways);
            Viewport->SetHideCursorDuringCapture(true);

            if (const TSharedPtr<SViewport> ViewportWidget = Viewport->GetGameViewportWidget())
            {
                // 대화의 키보드 포커스는 유지하며 마우스는 즉시 고정밀 캡처
                FReply& SlateOperations = PlayerController->GetLocalPlayer()->GetSlateOperations();
                SlateOperations.UseHighPrecisionMouseMovement(ViewportWidget.ToSharedRef());
                SlateOperations.LockMouseToWidget(ViewportWidget.ToSharedRef());
            }
        }

        FGameplayMouseState& State = GameplayControllers.FindOrAdd(PlayerController);
        State.FocusWidget = FocusWidget;
        State.bNeedsCentering = true;
        if (FSlateApplication::IsInitialized() && !MouseTickHandle.IsValid())
        {
            FSlateApplication& SlateApp = FSlateApplication::Get();
            MouseTickHandle = SlateApp.OnPostTick().AddStatic(&MaintainGameplayMouse);
            ActivationHandle = SlateApp.OnApplicationActivationStateChanged().AddLambda([](bool bActive)
            {
                if (!bActive) ReleaseCenterLock();
                for (auto& Entry : GameplayControllers) Entry.Value.bNeedsCentering = true;
            });
            ShutdownHandle = SlateApp.OnPreShutdown().AddStatic(&TBInputMode::Shutdown);
        }
    }
}

void TBInputMode::SetGameOnly(APlayerController* PlayerController)
{
    if (!PlayerController || !PlayerController->IsLocalController()) return;

    if (CenterLockController.Get() == PlayerController) ReleaseCenterLock();
    PlayerController->SetShowMouseCursor(false);
    FInputModeGameOnly InputMode;
    InputMode.SetConsumeCaptureMouseDown(false);
    PlayerController->SetInputMode(InputMode);
    CaptureGameplayMouse(PlayerController);
}

void TBInputMode::SetUIOnly(APlayerController* PlayerController, const TSharedPtr<SWidget>& WidgetToFocus)
{
    if (!PlayerController || !PlayerController->IsLocalController()) return;

    // UI가 버튼 해제를 소비하기 전에 유지 중인 기본 공격 종료
    if (ATBPlayer* Player = Cast<ATBPlayer>(PlayerController->GetPawn()))
    {
        Player->StopPrimaryAttack();
    }

    if (CenterLockController.Get() == PlayerController) ReleaseCenterLock();
    GameplayControllers.Remove(PlayerController);
    PlayerController->SetShowMouseCursor(true);
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(WidgetToFocus);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PlayerController->SetInputMode(InputMode);
    if (UGameViewportClient* Viewport = GetLocalViewport(PlayerController))
    {
        Viewport->SetHideCursorDuringCapture(false);
    }
}

void TBInputMode::SetGameAndUI(APlayerController* PlayerController, const TSharedPtr<SWidget>& WidgetToFocus)
{
    if (!PlayerController || !PlayerController->IsLocalController()) return;

    if (CenterLockController.Get() == PlayerController) ReleaseCenterLock();
    // 대화 위젯은 키보드 입력을 먼저 받되 시점 조작과 마우스 잠금은 유지
    PlayerController->SetShowMouseCursor(false);
    FInputModeGameAndUI InputMode;
    InputMode.SetWidgetToFocus(WidgetToFocus);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
    InputMode.SetHideCursorDuringCapture(true);
    PlayerController->SetInputMode(InputMode);
    CaptureGameplayMouse(PlayerController, WidgetToFocus);
}

void TBInputMode::Shutdown()
{
    ReleaseCenterLock();
    if (FSlateApplication::IsInitialized())
    {
        FSlateApplication& SlateApp = FSlateApplication::Get();
        SlateApp.OnPostTick().Remove(MouseTickHandle);
        SlateApp.OnApplicationActivationStateChanged().Remove(ActivationHandle);
        SlateApp.OnPreShutdown().Remove(ShutdownHandle);
    }
    MouseTickHandle.Reset();
    ActivationHandle.Reset();
    ShutdownHandle.Reset();
    GameplayControllers.Reset();
}
