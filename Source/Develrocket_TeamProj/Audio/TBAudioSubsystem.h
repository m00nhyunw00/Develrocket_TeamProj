#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Audio/TBAudioTypes.h"
#include "TBAudioSubsystem.generated.h"

class UAudioComponent;
class ATBLevelManager;
class ATBLobbyEndingDirector;
class UTBAnnouncementSet;
struct FTBAnnouncement;

// 상태가 유지되는 사운드(배경음, 볼륨, 덕킹)를 맵 단위로 관리하는 로컬 오디오 관리자
// 순간 효과음(피격, 발소리)은 GameplayCue·AnimNotify 담당으로 제외
// 복제 없이 각 클라이언트가 LevelManager의 매치 상태를 구독해 배경음 전환
// 맵 이동 시 새로 생성되므로 로비·전장이 각자 초기 상태 판단
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 전용 서버·에디터 프리뷰 월드 생성 제외
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	// 레벨 액터 BeginPlay 이후 LevelManager 구독 및 초기 배경음 결정
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// 맵 이탈 시 구독 해제 및 배경음 정리
	virtual void Deinitialize() override;

	// 배경음 ----------------------

	// 상태 변경 시에만 곡 교체, 같은 상태 재요청 무시
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void SetMusicState(ETBMusicState NewState);

	ETBMusicState GetMusicState() const { return CurrentMusicState; }

	// 볼륨 ----------------------

	// 분류별 볼륨 적용, 값 저장은 미포함
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void SetCategoryVolume(ETBVolumeCategory Category, float Volume);

	// 덕킹 ----------------------

	// 연출 시작·종료에 짝지어 호출, 중첩 요청 시 마지막 End에서만 복구
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void BeginMusicDuck();

	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void EndMusicDuck();

private:
	// 맵의 LevelManager 매치 이벤트 구독, 로비 맵 등 미배치 맵은 생략
	void BindLevelManager();
	void UnbindLevelManager();

	void HandleMatchStarted();
	void HandleMatchEnded();

	// 맵 진입 시점의 배경음 상태 판단 (메인 메뉴, 로비, 전장 대기, 진행 중 매치 중간 합류)
	ETBMusicState ResolveInitialMusicState() const;

	// 현재 재생 중인 배경음, 곡 교체 시 이전 컴포넌트는 페이드아웃 후 정리
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentMusic;

	// 배경음 상태와 함께 바뀌는 환경음 루프, 같은 소리가 이어지면 그대로 유지
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentAmbience;

	// 환경음 교체 (배경음 상태 변경 시 호출)
	void UpdateAmbience(ETBMusicState NewState, float FadeSeconds);

	// 알림 (Lyra의 메시지 구독 방식: 게임 코드는 이벤트만 방송, 여기서 구독해 소리 재생) ----------------------

	void PlayAnnouncement(const FTBAnnouncement& Announcement);

	// 매치 남은 시간 감시 (경고·카운트다운)
	void StartMatchClock();
	void TickMatchClock();

	void BindAnnouncementEvents();
	void UnbindAnnouncementEvents();
	void HandleSunStateChanged(UWorld* World, bool bSunUp);
	void HandleEndingStarted();

	UPROPERTY(Transient)
	TObjectPtr<UTBAnnouncementSet> Announcements;

	FTimerHandle MatchClockTimer;
	int32 LastClockSeconds = INDEX_NONE;

	FDelegateHandle SunStateHandle;
	FDelegateHandle EndingStartedHandle;
	TWeakObjectPtr<ATBLobbyEndingDirector> BoundEndingDirector;

	ETBMusicState CurrentMusicState = ETBMusicState::None;

	// 진행 중인 덕킹 요청 수
	int32 MusicDuckCount = 0;

	TWeakObjectPtr<ATBLevelManager> BoundLevelManager;
	FDelegateHandle MatchStartedHandle;
	FDelegateHandle MatchEndedHandle;
};
