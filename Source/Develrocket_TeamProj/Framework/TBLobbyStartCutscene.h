#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBLobbyStartCutscene.generated.h"

class USoundBase;

class ACameraActor;

// 컷신에서 열 문짝 하나
USTRUCT(BlueprintType)
struct FTBCutsceneDoorLeaf
{
	GENERATED_BODY()

	// 레벨에 배치된 문짝 (Movable이어야 움직임)
	UPROPERTY(EditInstanceOnly, Category = "Door")
	TObjectPtr<AActor> Door;

	// 열리는 각도 (방향은 카메라에서 멀어지는 쪽으로 자동 선택)
	UPROPERTY(EditInstanceOnly, Category = "Door", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float OpenAngle = 95.0f;

	// 경첩이 피벗 반대쪽 끝에 있음 (같은 메시를 복제만 해서 두 짝의 피벗이 같은 쪽에 있을 때 한쪽은 이걸 켬)
	UPROPERTY(EditInstanceOnly, Category = "Door")
	bool bHingeAtFarEdge = false;
};

/**
 * 로비 시작 컷신의 "쾅 이후" 연출 (L_MatchWait에 하나 배치)
 * 흐름: 카메라 제자리 180도 회전 → 문 열림 → 문 밖으로 전진 → 검은 화면
 * - LobbyManager가 각 머신의 쾅 순간에 PlayLocal을 부름 → 연출은 전부 로컬 (복제 없음)
 * - 서버의 전장 이동 시점은 GetDuration으로 계산
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API ATBLobbyStartCutscene : public AActor
{
	GENERATED_BODY()

public:
	ATBLobbyStartCutscene();

	// [로컬] 쾅 순간부터 연출 시작. Camera = 지금 보고 있는 컷신 카메라
	void PlayLocal(ACameraActor* Camera);

	// 쾅부터 검은 화면이 완성될 때까지 걸리는 시간
	float GetDuration() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(EditInstanceOnly, Category = "StartCutscene|Door")
	TArray<FTBCutsceneDoorLeaf> DoorLeaves;

	// 쾅 이후 회전을 시작하기까지 (흔들림이 가라앉을 시간)
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float TurnDelay = 0.7f;

	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.1", Units = "s"))
	float TurnTime = 1.6f;

	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.1", Units = "s"))
	float DoorOpenTime = 1.4f;

	// 문이 열리기 시작하고 카메라가 출발하기까지
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float DollyDelay = 0.6f;

	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.1", Units = "s"))
	float DollyTime = 2.4f;

	// 전진이 끝나기 이 시간 전부터 검은 화면으로
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Timing", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.8f;

	// 회전 후 카메라 Pitch (0 = 수평으로 문을 정면으로 봄)
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Camera", meta = (Units = "deg"))
	float TurnedPitch = 0.0f;

	// 회전 후 바라보는 방향으로 전진할 거리 (문을 지나 밖으로 나갈 만큼)
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Camera", meta = (ClampMin = "0.0", Units = "cm"))
	float DollyDistance = 650.0f;

	// 문이 열리기 시작할 때 소리
	UPROPERTY(EditAnywhere, Category = "StartCutscene|Sound")
	TObjectPtr<USoundBase> DoorOpenSound;

private:
	struct FDoorRuntime
	{
		TWeakObjectPtr<AActor> Door;
		FVector StartLocation = FVector::ZeroVector;
		FQuat StartRotation = FQuat::Identity;
		FVector Hinge = FVector::ZeroVector;
		float SignedAngle = 0.0f;
	};

	void PrepareDoors(const FVector& ViewerLocation);
	void UpdateDoors(float Alpha);
	void StartFade();

	TWeakObjectPtr<ACameraActor> CutsceneCamera;
	TArray<FDoorRuntime> Doors;

	FVector CameraStartLocation = FVector::ZeroVector;
	FRotator CameraStartRotation = FRotator::ZeroRotator;
	FVector DollyDirection = FVector::ForwardVector;

	float Elapsed = 0.0f;
	bool bPlaying = false;
	bool bFadeStarted = false;
	bool bDoorSoundPlayed = false;
};
