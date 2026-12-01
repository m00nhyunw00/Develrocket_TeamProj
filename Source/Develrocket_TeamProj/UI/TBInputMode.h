#pragma once

#include "CoreMinimal.h"

class APlayerController;
class SWidget;

// 로컬 게임 화면의 마우스 캡처·잠금과 UI 전환 공통 처리
namespace TBInputMode
{
    void SetGameOnly(APlayerController* PlayerController);
    void SetUIOnly(APlayerController* PlayerController, const TSharedPtr<SWidget>& WidgetToFocus);
    void SetGameAndUI(APlayerController* PlayerController, const TSharedPtr<SWidget>& WidgetToFocus);
    void Shutdown();
}
