#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TBSessionSubsystem.generated.h"

USTRUCT (BlueprintType)
struct FTBSessionInfo
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadOnly)
	int32 SearchIndex = INDEX_NONE;
	
	UPROPERTY(BlueprintReadOnly)
	FString HostName;
	
	UPROPERTY(BlueprintReadOnly)
	int32 CurrentPlayers = 0;
	
	UPROPERTY(BlueprintReadOnly)
	int32 MaxPlayers = 0;
	
	UPROPERTY(BLueprintReadOnly)
	int32 PingInMs = 0;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTBSessionsFound, const TArray<FTBSessionInfo>& /*Sessions*/, bool /*bWasSuccessful*/);
DECLARE_MULTICAST_DELEGATE(FOnTBHostSessionFailed);
DECLARE_MULTICAST_DELEGATE(FOnTBJoinSessionStarted);   // Join 요청을 받아들임 → 로딩 위젯 표시
DECLARE_MULTICAST_DELEGATE(FOnTBJoinSessionFailed);    // Join 실패 → 로딩 위젯 닫고 실패 표시

class UNetDriver;

// 남은 세션을 지운 "뒤에" 이어서 할 일
enum class ETBPendingSessionAction : uint8
{
	None,
	Host,
	Join
};

UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
	
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	
	UFUNCTION(BlueprintCallable)
	void HostSession(int32 NumPublicConnections);
	UFUNCTION(BlueprintCallable)
	void FindSessions(int32 MaxSearchResults);
	UFUNCTION(BlueprintCallable)
	void JoinSessionByIndex(int32 SearchIndex);
	
	FOnTBSessionsFound OnSessionsFound;
	FOnTBHostSessionFailed OnTBHostSessionFailed;
	FOnTBJoinSessionStarted OnTBJoinSessionStarted;
	FOnTBJoinSessionFailed OnTBJoinSessionFailed;

	// 호스트와 연결이 끊겨 메인 메뉴로 돌아가는 중이면 안내 문구가 남아 있음 (로딩 화면이 읽음)
	bool HasDisconnectNotice() const { return !DisconnectNotice.IsEmpty(); }
	const FText& GetDisconnectNotice() const { return DisconnectNotice; }
	void ClearDisconnectNotice() { DisconnectNotice = FText::GetEmpty(); }

private:
	// 실제 CreateSession (HostSession은 남은 세션 정리 여부를 판단하는 입구)
	void StartHostSession(int32 NumPublicConnections);
	void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void OnFindSessionsComplete(bool bWasSuccessful);
	void JoinFoundSession(const FOnlineSessionSearchResult& SearchResult);
	void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleJoinFailed();

	// 지난 방의 세션 정리
	bool HasExistingSession() const;
	void BeginDestroyExistingSession();
	void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void HandlePendingActionFailed(ETBPendingSessionAction FailedAction);

	// 연결 끊김·이동 실패 (GEngine 전역 이벤트)
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
	void HandlePostLoadMap(UWorld* LoadedWorld);   // 방 맵 도착 → 접속 성공으로 보고 bJoinInProgress 해제

private:
	IOnlineSessionPtr SessionInterface;

	// 예약된 행동 (DestroySession 완료 후 실행)
	ETBPendingSessionAction PendingAction = ETBPendingSessionAction::None;
	int32 PendingNumConnections = 0;
	FOnlineSessionSearchResult PendingJoinResult;   // 인덱스 대신 사본 (정리 중 새로고침해도 안전)

	bool bDestroyInProgress = false;   // DestroySession 중복 요청 방지
	bool bJoinInProgress = false;      // Join 클릭 ~ 접속 성공/실패 사이 (접속 실패 이벤트 판별용)

	FText DisconnectNotice;

	FOnDestroySessionCompleteDelegate DestroySessionCompleteDelegate;
	FDelegateHandle DestroySessionCompleteDelegateHandle;

	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
	
	bool bIsLAN = true;
	
	FOnCreateSessionCompleteDelegate CreateSessionCompleteDelegate;
	FDelegateHandle CreateSessionCompleteDelegateHandle;
	
	FOnFindSessionsCompleteDelegate FindSessionsCompleteDelegate;
	FDelegateHandle FindSessionsCompleteDelegateHandle;
	
	FOnJoinSessionCompleteDelegate JoinSessionCompleteDelegate;
	FDelegateHandle JoinSessionCompleteDelegateHandle;
	
	TSharedPtr<FOnlineSessionSearch> SessionSearch;
	
	FString LobbyMapPath = TEXT("/Game/_Game/Maps/L_MatchWait"); 
	
};