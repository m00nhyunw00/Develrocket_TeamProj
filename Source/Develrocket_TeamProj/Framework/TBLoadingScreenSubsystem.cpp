#include "Framework/TBLoadingScreenSubsystem.h"
#include "MoviePlayer.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Network/TBSessionSubsystem.h"

void UTBLoadingScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadingWidgetClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/_Game/Blueprints/UI/Loading/WBP_HostSpinner.WBP_HostSpinner_C"));
	SpinnerWidgetClass = LoadingWidgetClass;
	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UTBLoadingScreenSubsystem::OnPreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTBLoadingScreenSubsystem::OnPostLoadMap);

	// 세션 서브시스템이 먼저 초기화되도록 보장한 뒤 참가 이벤트 구독
	if (UTBSessionSubsystem* Session = Collection.InitializeDependency<UTBSessionSubsystem>())
	{
		Session->OnTBJoinSessionStarted.AddUObject(this, &UTBLoadingScreenSubsystem::HandleJoinSessionStarted);
		Session->OnTBJoinSessionFailed.AddUObject(this, &UTBLoadingScreenSubsystem::HandleJoinSessionFailed);
	}
}

void UTBLoadingScreenSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UTBSessionSubsystem* Session = GI->GetSubsystem<UTBSessionSubsystem>())
		{
			Session->OnTBJoinSessionStarted.RemoveAll(this);
			Session->OnTBJoinSessionFailed.RemoveAll(this);
		}
	}

	HideOverlay();
	Super::Deinitialize();
}

void UTBLoadingScreenSubsystem::OnPreLoadMap(const FString& Mapname)
{
	if (IsRunningDedicatedServer()) return;

	const FString ShortName = FPackageName::GetShortName(UWorld::RemovePIEPrefix(Mapname));
	UE_LOG(LogTemp, Log, TEXT("[TBLoading] PreLoadMap: %s -> %s"), *Mapname, *ShortName);

	TSubclassOf<UUserWidget> ClassToShow = nullptr;
	float MinDisplayTime = 0.f;
	bool bShowSpinner = true;
	FText Message;

	const UGameInstance* GI = GetGameInstance();
	const UTBSessionSubsystem* Session = GI ? GI->GetSubsystem<UTBSessionSubsystem>() : nullptr;

	if (Session && Session->HasDisconnectNotice())
	{
		// 호스트와 끊겨 메인 메뉴로 돌아가는 중 → 회오리 없이 안내 문구만
		// 표시 시간은 메인 메뉴 도착 후 오버레이가 이어서 맡음
		ClassToShow = LoadingWidgetClass;
		bShowSpinner = false;
		Message = Session->GetDisconnectNotice();
	}
	else if (ShortName == LoadingScreenMapName)
	{
		ClassToShow = LoadingWidgetClass;
		MinDisplayTime = 2.0f;
	}
	else if (ShortName == SpinnerMapName)
	{
		ClassToShow = SpinnerWidgetClass;
		MinDisplayTime = 0.5f;
	}

	if (!ClassToShow) return;

	UUserWidget* Widget = CreateLoadingWidget(bShowSpinner, Message);
	if (!Widget) return;

	FLoadingScreenAttributes Attr;
	Attr.bAutoCompleteWhenLoadingCompletes = true;
	Attr.MinimumLoadingScreenDisplayTime = MinDisplayTime;
	Attr.WidgetLoadingScreen = Widget->TakeWidget();
	GetMoviePlayer()->SetupLoadingScreen(Attr);
}

void UTBLoadingScreenSubsystem::OnPostLoadMap(UWorld* LoadedWorld)
{
	// PostLoadMap은 전역 → PIE 다중 창이면 다른 창의 맵 로드도 들어옴
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// 이전 맵의 오버레이는 월드와 함께 뷰포트에서 빠졌으므로 참조만 정리
	HideOverlay();

	UTBSessionSubsystem* Session = GetGameInstance()->GetSubsystem<UTBSessionSubsystem>();
	if (!Session || !Session->HasDisconnectNotice())
	{
		return;
	}

	// 메인 메뉴 도착 후에도 안내를 잠시 유지 (PIE는 MoviePlayer가 없어 여기서만 보임)
	ShowOverlay(false, Session->GetDisconnectNotice());
	Session->ClearDisconnectNotice();

	LoadedWorld->GetTimerManager().SetTimer(OverlayHideTimerHandle, this,
		&UTBLoadingScreenSubsystem::HideOverlay, DisconnectNoticeDuration, false);
}

void UTBLoadingScreenSubsystem::HandleJoinSessionStarted()
{
	// 세션 참가 ~ 맵 이동 전까지의 대기 화면. 맵 이동이 시작되면 MoviePlayer 로딩 화면이 이어받음
	ShowOverlay(true, FText::GetEmpty());
}

void UTBLoadingScreenSubsystem::HandleJoinSessionFailed()
{
	HideOverlay();
}

UUserWidget* UTBLoadingScreenSubsystem::CreateLoadingWidget(bool bShowSpinner, const FText& Message)
{
	if (!LoadingWidgetClass)
	{
		return nullptr;
	}

	UUserWidget* Widget = CreateWidget<UUserWidget>(GetGameInstance(), LoadingWidgetClass);
	if (!Widget)
	{
		return nullptr;
	}

	if (!bShowSpinner)
	{
		if (UWidget* Spinner = Widget->GetWidgetFromName(SpinnerWidgetName))
		{
			Spinner->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (!Message.IsEmpty() && Widget->WidgetTree)
	{
		// 위젯 트리의 첫 TextBlock("Loading...")에 문구를 넣음
		// WBP에서 이름을 StatusText로 바꿔 두면 그 위젯을 우선 사용
		UTextBlock* Text = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("StatusText")));
		if (!Text)
		{
			Widget->WidgetTree->ForEachWidget([&Text](UWidget* Child)
			{
				if (!Text)
				{
					Text = Cast<UTextBlock>(Child);
				}
			});
		}

		if (Text)
		{
			Text->SetText(Message);
		}
	}

	return Widget;
}

void UTBLoadingScreenSubsystem::ShowOverlay(bool bShowSpinner, const FText& Message)
{
	HideOverlay();

	OverlayWidget = CreateLoadingWidget(bShowSpinner, Message);
	if (OverlayWidget)
	{
		// 배경 이미지가 Visible이라 아래 메뉴 클릭을 막아 줌 (참가 중 다른 방 연타 방지)
		OverlayWidget->AddToViewport(OverlayZOrder);
	}
}

void UTBLoadingScreenSubsystem::HideOverlay()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(OverlayHideTimerHandle);
	}

	if (OverlayWidget)
	{
		OverlayWidget->RemoveFromParent();
		OverlayWidget = nullptr;
	}
}
