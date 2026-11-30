#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Audio/TBAudioTypes.h"
#include "TBAudioSubsystem.generated.h"

class UAudioComponent;
class ATBLevelManager;

// 맵마다 하나씩 생기는 로컬 오디오 관리자. 상태를 기억해야 하는 사운드만 담당 (배경음, 볼륨, 덕킹)
// [이해] 순간 효과음(피격, 발소리)은 여기서 재생하지 않음 → GameplayCue, AnimNotify에서 각자 재생
// [이해] 복제하지 않음. 각 클라가 LevelManager의 복제 상태(매치 시작/종료)를 보고 스스로 배경음을 바꿈
// [이해] WorldSubsystem이라 맵 이동 시 새로 생성됨 → 로비와 전장이 각자 초기 상태를 판단
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 소리가 필요 없는 환경(전용 서버, 에디터 프리뷰 월드)에서는 생성하지 않음
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	// 레벨의 액터들이 BeginPlay된 뒤 호출 → LevelManager 구독, 초기 배경음 결정
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	// 맵을 떠날 때 구독 해제, 배경음 정리
	virtual void Deinitialize() override;

	// 배경음 ----------------------

	// 상태가 바뀌었을 때만 곡 교체 (같은 상태 재요청은 무시)
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void SetMusicState(ETBMusicState NewState);

	ETBMusicState GetMusicState() const { return CurrentMusicState; }

	// 볼륨 ----------------------

	// 0~1 값으로 분류별 볼륨 적용 (저장은 별도, 여기서는 적용만)
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void SetCategoryVolume(ETBVolumeCategory Category, float Volume);

	// 덕킹 ----------------------

	// 연출 시작/끝에서 짝지어 호출. 여러 곳에서 겹쳐 요청해도 마지막 End에서만 복구
	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void BeginMusicDuck();

	UFUNCTION(BlueprintCallable, Category = "TB|Audio")
	void EndMusicDuck();

private:
	// 맵에 있는 LevelManager를 찾아 매치 이벤트 구독 (로비 맵에는 없을 수 있음)
	void BindLevelManager();
	void UnbindLevelManager();

	void HandleMatchStarted();
	void HandleMatchEnded();

	// 맵 진입 시점의 배경음 상태 판단 (로비 / 전장 대기 / 이미 진행 중인 매치에 중간 합류)
	ETBMusicState ResolveInitialMusicState() const;

	// 현재 재생 중인 배경음. 곡 교체 시 이전 컴포넌트는 페이드아웃 후 정리
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentMusic;

	ETBMusicState CurrentMusicState = ETBMusicState::None;

	// BeginMusicDuck 중첩 횟수
	int32 MusicDuckCount = 0;

	TWeakObjectPtr<ATBLevelManager> BoundLevelManager;
	FDelegateHandle MatchStartedHandle;
	FDelegateHandle MatchEndedHandle;
};
