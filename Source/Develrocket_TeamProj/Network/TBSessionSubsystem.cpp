#include "Network/TBSessionSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"
#include "Online/OnlineSessionNames.h"

namespace
{
	// 480은 전 세계 개발자가 같이 쓰는 ID → 우리 방만 골라내기 위한 표시 (방 생성·검색이 같은 값을 써야 함)
	const FName TBGameKey(TEXT("TB_GAME"));
	const FString TBGameValue(TEXT("TheBlood"));
}

void UTBSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FindSessionsCompleteDelegate.BindUObject(this, &UTBSessionSubsystem::OnFindSessionsComplete);
	JoinSessionCompleteDelegate.BindUObject(this, &UTBSessionSubsystem::OnJoinSessionComplete);
	CreateSessionCompleteDelegate.BindUObject(this, &UTBSessionSubsystem::OnCreateSessionComplete);
	DestroySessionCompleteDelegate.BindUObject(this, &UTBSessionSubsystem::OnDestroySessionComplete);

	// GEngine은 GameInstance보다 오래 살아 있으므로 Deinitialize에서 반드시 해제
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UTBSessionSubsystem::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UTBSessionSubsystem::HandleTravelFailure);
	}
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTBSessionSubsystem::HandlePostLoadMap);

	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetWorld());
	if (!OnlineSubsystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] OnlineSubsystem not found"));
		return;
	}

	SessionInterface = OnlineSubsystem->GetSessionInterface();

	bIsLAN = OnlineSubsystem->GetSubsystemName() == FName(TEXT("NULL"));

	UE_LOG(LogTemp, Log, TEXT("[TBSession] Subsystem: %s / Valid: %s"),
		*OnlineSubsystem->GetSubsystemName().ToString(),
		SessionInterface.IsValid() ? TEXT("true") : TEXT("false"));
}

void UTBSessionSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
	}

	Super::Deinitialize();
}

void UTBSessionSubsystem::HostSession(int32 NumPublicConnections)
{
	UE_LOG(LogTemp, Log, TEXT("[TBSession] HostSession called (Num=%d)"), NumPublicConnections);

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] HostSession Failed: SessionInterface invalid"));
		OnTBHostSessionFailed.Broadcast();
		return;
	}

	// 다른 예약(예: Join)이 진행 중이면 이번 요청은 실패 처리 → 팝업이 닫히도록
	if (PendingAction != ETBPendingSessionAction::None)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] HostSession ignored: pending action in progress"));
		OnTBHostSessionFailed.Broadcast();
		return;
	}

	// 지난 방의 세션이 남아 있으면(호스트가 나가서 쫓겨난 경우 등) 먼저 지우고, 완료 콜백에서 이어서 Host
	if (HasExistingSession() || bDestroyInProgress)
	{
		PendingAction = ETBPendingSessionAction::Host;
		PendingNumConnections = NumPublicConnections;
		BeginDestroyExistingSession();
		return;
	}

	StartHostSession(NumPublicConnections);
}

void UTBSessionSubsystem::StartHostSession(int32 NumPublicConnections)
{
	FOnlineSessionSettings SessionSettings;
	SessionSettings.NumPublicConnections = NumPublicConnections;
	SessionSettings.bIsLANMatch = bIsLAN;
	SessionSettings.bShouldAdvertise = true;
	SessionSettings.bAllowJoinInProgress = true; // 데스 매치이지만 우선은 참가가능하도록
	SessionSettings.bUsesPresence = true;
	SessionSettings.bUseLobbiesIfAvailable = true;
	SessionSettings.bIsDedicated = false;

	// 로비 데이터로 올려야 검색 쪽에서 Steam 필터로 걸 수 있음
	SessionSettings.Set(TBGameKey, TBGameValue, EOnlineDataAdvertisementType::ViaOnlineService);

	CreateSessionCompleteDelegateHandle = SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegate);

	const bool bRequested = SessionInterface->CreateSession(0, NAME_GameSession, SessionSettings);

	if (!bRequested)
	{
		SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] CreateSession request failed"));
		OnTBHostSessionFailed.Broadcast();
	}
}

void UTBSessionSubsystem::FindSessions(int32 MaxSearchResults)
{
	UE_LOG(LogTemp, Log, TEXT("[TBSession] FindSessions called (Num=%d)"), MaxSearchResults);

	if (!SessionInterface.IsValid())
	{
		OnSessionsFound.Broadcast(TArray<FTBSessionInfo>(), false);
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] FindSession Failed: SessionInterface invalid"));
		return;
	}

	SessionSearch = MakeShared<FOnlineSessionSearch>();
	SessionSearch->MaxSearchResults = MaxSearchResults;
	SessionSearch->bIsLanQuery = bIsLAN;
	SessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
	// Steam 서버에서 우리 방만 걸러 받음
	// (없으면 480 공용 로비 중 아무거나 N개만 받아 오므로 친구 방이 결과에 안 들어올 수 있음)
	SessionSearch->QuerySettings.Set(TBGameKey, TBGameValue, EOnlineComparisonOp::Equals);

	FindSessionsCompleteDelegateHandle = SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);

	const bool bRequested = SessionInterface->FindSessions(0, SessionSearch.ToSharedRef());

	if (!bRequested)
	{
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
		OnSessionsFound.Broadcast(TArray<FTBSessionInfo>(), false);
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] FindSessions request failed"));
	}
}

void UTBSessionSubsystem::JoinSessionByIndex(int32 SearchIndex)
{
	//검색결과가 없거나, 번호가 배열 범위를 벗어나면 중단 (크래시 방지)
	if (!SessionSearch.IsValid() || !SessionSearch->SearchResults.IsValidIndex(SearchIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] JoinSessionByIndex: invalid index %d"), SearchIndex);
		OnTBJoinSessionFailed.Broadcast();
		return;
	}

	if (!SessionInterface.IsValid() || PendingAction != ETBPendingSessionAction::None || bJoinInProgress)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] JoinSessionByIndex ignored: invalid interface or busy"));
		OnTBJoinSessionFailed.Broadcast();
		return;
	}

	// 여기부터는 접속 시도로 봄 → 로딩 위젯 표시
	bJoinInProgress = true;
	OnTBJoinSessionStarted.Broadcast();

	if (HasExistingSession() || bDestroyInProgress)
	{
		PendingAction = ETBPendingSessionAction::Join;
		PendingJoinResult = SessionSearch->SearchResults[SearchIndex];   // 사본 저장
		BeginDestroyExistingSession();
		return;
	}

	JoinFoundSession(SessionSearch->SearchResults[SearchIndex]);
}

void UTBSessionSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
	}

	UE_LOG(LogTemp, Log, TEXT("[TBSession] OnCreateSessionComplete: %s / Success: %s"),
		*SessionName.ToString(), bWasSuccessful ? TEXT("true") : TEXT("false"));

	if (!bWasSuccessful)
	{
		OnTBHostSessionFailed.Broadcast();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->ServerTravel(LobbyMapPath + TEXT("?listen"));
	}
}

void UTBSessionSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
	}

	TArray<FTBSessionInfo> Sessions;

	if (!SessionSearch.IsValid() || !bWasSuccessful)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] FindSessions failed"));
		OnSessionsFound.Broadcast(Sessions, false);
		return;
	}

	for (int32 i = 0; i < SessionSearch->SearchResults.Num();++i)
	{
		const FOnlineSessionSearchResult& Result = SessionSearch->SearchResults[i];

		FString GameKey;
		if (!Result.Session.SessionSettings.Get(TBGameKey, GameKey) || GameKey != TBGameValue)
		{
			continue;   // 다른 게임(480 공용) 세션은 목록에서 제외
		}

		FTBSessionInfo Info;
		Info.SearchIndex = i;
		Info.HostName = Result.Session.OwningUserName;                   // 방 만든 사람 이름
		Info.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections; // Host 때 넣은 최대 인원
		Info.CurrentPlayers = Info.MaxPlayers - Result.Session.NumOpenPublicConnections; // 최대 - 빈자리 = 현재 인원
		Info.PingInMs = Result.PingInMs;   // 핑

		Sessions.Add(Info);
	}

	UE_LOG(LogTemp,Log, TEXT("[TBSession] Found %d session(s)"), Sessions.Num());

	OnSessionsFound.Broadcast(Sessions, true);
}

void UTBSessionSubsystem::JoinFoundSession(const FOnlineSessionSearchResult& SearchResult)
{
	UE_LOG(LogTemp, Log, TEXT("[TBSession] JoinFoundSession Called"));

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] JoinFoundSession Failed: SessionInterface invalid"));
		HandleJoinFailed();
		return;
	}

	JoinSessionCompleteDelegateHandle=SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegate);

	const bool bRequested = SessionInterface->JoinSession(0, NAME_GameSession, SearchResult);

	if (!bRequested)
	{
		SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] JoinSession request failed"));
		HandleJoinFailed();
	}
}

void UTBSessionSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
	}

	UE_LOG(LogTemp, Log, TEXT("[TBSession] OnJoinSessionComplete: %s / Result: %s"),
		*SessionName.GetPlainNameString(), LexToString(Result));

	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		HandleJoinFailed();
		return;
	}

	FString ConnectString;
	if (!SessionInterface.IsValid() || !SessionInterface->GetResolvedConnectString(SessionName, ConnectString))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] Could not resolve connect string"));
		HandleJoinFailed();
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[TBSession] ConnectString: %s"), *ConnectString);

	UGameInstance* GI = GetGameInstance();
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;

	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBSession] No local PlayerController"));
		HandleJoinFailed();
		return;
	}

	// 실제 접속은 다음 틱부터 진행 → 실패하면 HandleNetworkFailure/HandleTravelFailure로 들어옴
	PC->ClientTravel(ConnectString, TRAVEL_Absolute);
}

void UTBSessionSubsystem::HandleJoinFailed()
{
	bJoinInProgress = false;
	OnTBJoinSessionFailed.Broadcast();
}

bool UTBSessionSubsystem::HasExistingSession() const
{
	return SessionInterface.IsValid() && SessionInterface->GetNamedSession(NAME_GameSession) != nullptr;
}

void UTBSessionSubsystem::BeginDestroyExistingSession()
{
	// 이미 지우는 중이면 새로 요청하지 않음 → 진행 중인 Destroy의 완료 콜백이 예약을 처리
	if (bDestroyInProgress || !SessionInterface.IsValid())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[TBSession] Destroying leftover session"));

	bDestroyInProgress = true;
	DestroySessionCompleteDelegateHandle =
		SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);

	if (!SessionInterface->DestroySession(NAME_GameSession))
	{
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
		bDestroyInProgress = false;

		// OSS에 따라 실패해도 콜백을 "즉시" 불러 이미 처리했을 수 있음
		// → 아직 예약이 남아 있을 때만 여기서 실패 처리 (중복 Broadcast 방지)
		if (PendingAction != ETBPendingSessionAction::None)
		{
			const ETBPendingSessionAction Failed = PendingAction;
			PendingAction = ETBPendingSessionAction::None;
			HandlePendingActionFailed(Failed);
		}
	}
}

void UTBSessionSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
	}
	bDestroyInProgress = false;

	UE_LOG(LogTemp, Log, TEXT("[TBSession] OnDestroySessionComplete: %s / Success: %s"),
		*SessionName.ToString(), bWasSuccessful ? TEXT("true") : TEXT("false"));

	// 재진입 대비: NULL OSS는 DestroySession 안에서 이 콜백을 바로 부를 수 있음
	// → 이어서 할 일을 로컬로 꺼내고 멤버는 먼저 비움
	const ETBPendingSessionAction Action = PendingAction;
	PendingAction = ETBPendingSessionAction::None;

	if (Action == ETBPendingSessionAction::None)
	{
		return;   // 쫓겨났을 때의 정리 등, 이어서 할 일 없음
	}

	// 실패했거나 지웠는데도 남아 있으면 재시도하지 않고 실패 처리 (무한 반복 방지)
	if (!bWasSuccessful || HasExistingSession())
	{
		HandlePendingActionFailed(Action);
		return;
	}

	switch (Action)
	{
	case ETBPendingSessionAction::Host:
		StartHostSession(PendingNumConnections);
		break;
	case ETBPendingSessionAction::Join:
		JoinFoundSession(PendingJoinResult);
		break;
	default:
		break;
	}
}

void UTBSessionSubsystem::HandlePendingActionFailed(ETBPendingSessionAction FailedAction)
{
	if (FailedAction == ETBPendingSessionAction::Host)
	{
		OnTBHostSessionFailed.Broadcast();
	}
	else if (FailedAction == ETBPendingSessionAction::Join)
	{
		HandleJoinFailed();
	}
}

void UTBSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver,
	ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	// GEngine 델리게이트는 전역 → PIE 다중 창이면 다른 창의 실패도 들어옴. 내 GameInstance 것만 처리
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[TBSession] NetworkFailure: %s / %s / Driver: %s"),
		ENetworkFailure::ToString(FailureType), *ErrorString,
		NetDriver ? *NetDriver->NetDriverName.ToString() : TEXT("None"));

	// 1) 접속해 있던 방에서 끊김 (호스트 종료·타임아웃) → 엔진이 메인 메뉴로 보냄
	if (World && World->GetNetMode() == NM_Client && NetDriver && NetDriver->NetDriverName == NAME_GameNetDriver)
	{
		bJoinInProgress = false;

		// 호스트가 정상 종료하면 연결 종료 신호가 와서 ConnectionLost, 크래시 등은 응답이 없어 Timeout
		DisconnectNotice = (FailureType == ENetworkFailure::ConnectionTimeout)
			? NSLOCTEXT("TBSession", "HostConnectionTimeout", "호스트와의 연결이 끊어졌습니다")
			: NSLOCTEXT("TBSession", "HostClosedConnection", "호스트가 연결을 종료했습니다");

		if (HasExistingSession())
		{
			BeginDestroyExistingSession();   // PendingAction이 None이므로 콜백에서 정리만 하고 끝
		}
		return;
	}

	// 2) 방에 들어가는 중 실패 (World가 비어 있거나 아직 메인 메뉴 월드)
	if (bJoinInProgress)
	{
		HandleJoinFailed();
		if (HasExistingSession())
		{
			BeginDestroyExistingSession();
		}
	}
}

void UTBSessionSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// 클라이언트로 방 맵에 도착했으면 접속 성공 → 다음 실패 이벤트는 "쫓겨남"으로 처리
	if (LoadedWorld->GetNetMode() == NM_Client)
	{
		bJoinInProgress = false;
	}
}

void UTBSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[TBSession] TravelFailure: %s / %s"), ETravelFailure::ToString(FailureType), *ErrorString);

	if (bJoinInProgress)
	{
		HandleJoinFailed();
		if (HasExistingSession())
		{
			BeginDestroyExistingSession();
		}
	}
}
