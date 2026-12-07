#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TimerManager.h"
#include "TBLoadingScreenSubsystem.generated.h"

class UUserWidget;

// 로딩 화면 담당
// - 맵 이동 중: MoviePlayer 로딩 화면 (패키지/Standalone에서만 보임, PIE에서는 엔진이 띄우지 않음)
// - 맵 안에서: 뷰포트 오버레이 (세션 참가 대기, 호스트 연결 종료 안내)
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBLoadingScreenSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	void OnPreLoadMap(const FString & Mapname);
	void OnPostLoadMap(UWorld* LoadedWorld);

	// Seamless Travel은 LoadMap을 거치지 않아 PreLoadMap(MoviePlayer 로딩 화면)이 없음
	// → 이동 시작 시 같은 위젯을 뷰포트에 띄우고, 도착(PostLoadMap) 후 최소 표시 시간을 채우고 내림
	void OnSeamlessTravelStart(UWorld* CurrentWorld, const FString& MapName);

	// 맵 이름 → 띄울 로딩 위젯·최소 표시 시간 (없으면 false)
	bool GetLoadingScreenForMap(const FString& ShortMapName, float& OutMinDisplayTime) const;

	// 세션 참가 시작/실패 (TBSessionSubsystem 방송)
	void HandleJoinSessionStarted();
	void HandleJoinSessionFailed();

	// 로딩 위젯 생성 + 회오리 표시 여부·문구 적용 (WBP는 그대로 두고 이름으로 찾아 바꿈)
	UUserWidget* CreateLoadingWidget(bool bShowSpinner, const FText& Message);

	void ShowOverlay(bool bShowSpinner, const FText& Message);
	void HideOverlay();

	UPROPERTY()
	TSubclassOf<UUserWidget> LoadingWidgetClass;

	UPROPERTY()
	TSubclassOf<UUserWidget> SpinnerWidgetClass;

	// 지금 뷰포트에 떠 있는 오버레이 (맵이 바뀌면 엔진이 뷰포트에서 제거)
	UPROPERTY()
	TObjectPtr<UUserWidget> OverlayWidget;

	FTimerHandle OverlayHideTimerHandle;

	// Seamless Travel 로딩 오버레이 (맵이 바뀌어도 유지되도록 자동 제거를 끄고 띄움)
	bool bSeamlessOverlay = false;
	double SeamlessOverlayShownTime = 0.0;
	float SeamlessOverlayMinDisplayTime = 0.0f;

	// 로딩 화면을 띄울 맵
	FString LoadingScreenMapName = TEXT("L_Battlefield");
	FString SpinnerMapName = TEXT("L_MatchWait");

	// WBP_HostSpinner 안의 회오리 이미지 이름
	FName SpinnerWidgetName = TEXT("Spinner");

	// 메인 메뉴 위에 메뉴보다 위로 덮기
	int32 OverlayZOrder = 1000;

	// 연결 종료 안내를 메인 메뉴에서 보여 주는 시간
	float DisconnectNoticeDuration = 3.0f;
};
