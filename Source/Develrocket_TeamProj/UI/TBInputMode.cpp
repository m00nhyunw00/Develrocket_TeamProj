#include "UI/TBInputMode.h"

#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SViewport.h"

namespace
{
    UGameViewportClient* GetLocalViewport(APlayerController* PlayerController)
    {
        const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
        return LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    }

    bool CenterMouseWhenReady(APlayerController* PlayerController)
    {
        const UGameViewportClient* Viewport = GetLocalViewport(PlayerController);
        const TSharedPtr<SViewport> ViewportWidget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
        int32 Width = 0;
        int32 Height = 0;
        PlayerController->GetViewportSize(Width, Height);
        if (!ViewportWidget || Width <= 0 || Height <= 0) return false;

        // 다른 창을 사용 중이면 실제 게임 뷰포트 캡처가 복구될 때까지 대기
        if (!FSlateApplication::Get().IsActive() || !ViewportWidget->HasMouseCapture()) return false;

        const FVector2D WidgetSize = ViewportWidget->GetCachedGeometry().GetLocalSize();
        if (WidgetSize.X <= 0.0 || WidgetSize.Y <= 0.0) return false;

        PlayerController->SetMouseLocation(Width / 2, Height / 2);
        return true;
    }

    void CaptureGameplayMouse(APlayerController* PlayerController)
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

        // 상태 전환 시 한 번만 중앙 배치, 이후에는 고정밀 상대 이동 입력 사용
        if (!CenterMouseWhenReady(PlayerController))
        {
            const TWeakObjectPtr<APlayerController> WeakController(PlayerController);
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakController](float)
            {
                APlayerController* PC = WeakController.Get();
                UGameViewportClient* Viewport = GetLocalViewport(PC);
                // 로딩 중 UI가 열렸거나 플레이가 종료되면 지연된 중앙 이동 취소
                if (!PC || !PC->IsLocalController() || PC->bShowMouseCursor || !Viewport
                    || Viewport->GetMouseCaptureMode() != EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown)
                {
                    return false;
                }
                return !CenterMouseWhenReady(PC);
            }));
        }
    }
}

void TBInputMode::SetGameOnly(APlayerController* PlayerController)
{
    if (!PlayerController || !PlayerController->IsLocalController()) return;

    PlayerController->SetShowMouseCursor(false);
    FInputModeGameOnly InputMode;
    InputMode.SetConsumeCaptureMouseDown(false);
    PlayerController->SetInputMode(InputMode);
    CaptureGameplayMouse(PlayerController);
}

void TBInputMode::SetUIOnly(APlayerController* PlayerController, const TSharedPtr<SWidget>& WidgetToFocus)
{
    if (!PlayerController || !PlayerController->IsLocalController()) return;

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

    // 대화 위젯은 키보드 입력을 먼저 받되 시점 조작과 마우스 잠금은 유지
    PlayerController->SetShowMouseCursor(false);
    FInputModeGameAndUI InputMode;
    InputMode.SetWidgetToFocus(WidgetToFocus);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
    InputMode.SetHideCursorDuringCapture(true);
    PlayerController->SetInputMode(InputMode);
    CaptureGameplayMouse(PlayerController);
}
