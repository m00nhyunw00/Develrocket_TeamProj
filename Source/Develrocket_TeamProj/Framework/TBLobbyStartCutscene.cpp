#include "Framework/TBLobbyStartCutscene.h"

#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	// 0~1 구간 진행도 (시작 전 0, 끝난 뒤 1)
	float Progress(float Time, float Start, float Duration)
	{
		return FMath::Clamp((Time - Start) / FMath::Max(Duration, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
	}

	float EaseInOut(float Alpha)
	{
		return FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	}
}

ATBLobbyStartCutscene::ATBLobbyStartCutscene()
{
	// 연출 중에만 Tick
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	// 레벨 인스턴스에서 바꿀 수 있는 기본값
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultDoorSound(
		TEXT("/Game/_Game/Audio/SFX/World/doorOpen_1.doorOpen_1"));
	DoorOpenSound = DefaultDoorSound.Object;
}

float ATBLobbyStartCutscene::GetDuration() const
{
	// 회전 대기 → 회전 → (문 열림 시작) → 전진 대기 → 전진 (페이드는 전진 끝에 맞춰 끝남)
	return TurnDelay + TurnTime + DollyDelay + DollyTime;
}

void ATBLobbyStartCutscene::PlayLocal(ACameraActor* Camera)
{
	if (!Camera || bPlaying)
	{
		return;
	}

	CutsceneCamera = Camera;
	CameraStartLocation = Camera->GetActorLocation();
	CameraStartRotation = Camera->GetActorRotation();

	// 180도 돈 뒤 바라볼 수평 방향 = 전진 방향
	DollyDirection = FRotator(0.0f, CameraStartRotation.Yaw + 180.0f, 0.0f).Vector();

	PrepareDoors(CameraStartLocation);

	Elapsed = 0.0f;
	bFadeStarted = false;
	bDoorSoundPlayed = false;
	bPlaying = true;
	SetActorTickEnabled(true);
}

void ATBLobbyStartCutscene::PrepareDoors(const FVector& ViewerLocation)
{
	Doors.Reset();

	for (const FTBCutsceneDoorLeaf& Leaf : DoorLeaves)
	{
		AActor* Door = Leaf.Door;
		if (!Door || !Door->GetRootComponent())
		{
			continue;
		}

		// Static이면 움직이지 않으므로 Movable로 (레벨에서 미리 바꿔 두는 게 정석)
		if (Door->GetRootComponent()->Mobility != EComponentMobility::Movable)
		{
			Door->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		}

		FDoorRuntime Runtime;
		Runtime.Door = Door;
		Runtime.StartLocation = Door->GetActorLocation();
		Runtime.StartRotation = Door->GetActorQuat();

		// 문짝 가운데 (수평), 경첩 = 피벗 또는 피벗 반대쪽 끝(피벗 → 가운데 거리의 2배 지점)
		FVector Center = Door->GetComponentsBoundingBox(true).GetCenter();
		Center.Z = Runtime.StartLocation.Z;
		Runtime.Hinge = Leaf.bHingeAtFarEdge
			? Runtime.StartLocation + 2.0f * (Center - Runtime.StartLocation)
			: Runtime.StartLocation;

		// 두 방향 중 다 열렸을 때 문짝 가운데가 카메라에서 더 먼 쪽 = 바깥으로 열림
		auto OpenedCenterDistance = [&](float SignedAngle)
		{
			const FQuat Delta(FVector::UpVector, FMath::DegreesToRadians(SignedAngle));
			const FVector Opened = Runtime.Hinge + Delta.RotateVector(Center - Runtime.Hinge);
			return FVector::DistSquared2D(Opened, ViewerLocation);
		};
		Runtime.SignedAngle = OpenedCenterDistance(Leaf.OpenAngle) >= OpenedCenterDistance(-Leaf.OpenAngle)
			? Leaf.OpenAngle
			: -Leaf.OpenAngle;

		Doors.Add(Runtime);
	}
}

void ATBLobbyStartCutscene::UpdateDoors(float Alpha)
{
	const float Eased = EaseInOut(Alpha);
	for (const FDoorRuntime& Runtime : Doors)
	{
		AActor* Door = Runtime.Door.Get();
		if (!Door)
		{
			continue;
		}

		// 경첩을 중심으로 위치와 회전을 함께 돌림 (피벗이 경첩이 아닌 문짝도 자연스럽게 열림)
		const FQuat Delta(FVector::UpVector, FMath::DegreesToRadians(Runtime.SignedAngle * Eased));
		const FVector Location = Runtime.Hinge + Delta.RotateVector(Runtime.StartLocation - Runtime.Hinge);
		Door->SetActorLocationAndRotation(Location, Delta * Runtime.StartRotation);
	}
}

void ATBLobbyStartCutscene::StartFade()
{
	bFadeStarted = true;

	// 검은 화면을 유지한 채 이동
	// 오디오 페이드는 끔: Seamless Travel은 카메라 매니저를 전장으로 가져가므로,
	// 유지 중인 오디오 페이드가 클라이언트에서 전장 볼륨을 매 프레임 0으로 덮어씀
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (APlayerCameraManager* CameraManager = PC ? PC->PlayerCameraManager.Get() : nullptr)
	{
		CameraManager->StartCameraFade(0.0f, 1.0f, FadeOutTime, FLinearColor::Black, /*bShouldFadeAudio=*/false, /*bHoldWhenFinished=*/true);
	}
}

void ATBLobbyStartCutscene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ACameraActor* Camera = CutsceneCamera.Get();
	if (!bPlaying || !Camera)
	{
		SetActorTickEnabled(false);
		return;
	}

	Elapsed += DeltaSeconds;

	const float TurnEnd = TurnDelay + TurnTime;
	const float DollyStart = TurnEnd + DollyDelay;
	const float DollyEnd = DollyStart + DollyTime;

	// 1) 제자리 180도 회전 (수평으로 고개를 들며)
	const float Turn = EaseInOut(Progress(Elapsed, TurnDelay, TurnTime));
	const FRotator Rotation(
		FMath::Lerp(CameraStartRotation.Pitch, TurnedPitch, Turn),
		CameraStartRotation.Yaw + 180.0f * Turn,
		0.0f);

	// 2) 회전이 끝나면 문 열림
	if (!bDoorSoundPlayed && Elapsed >= TurnEnd)
	{
		bDoorSoundPlayed = true;
		UGameplayStatics::PlaySound2D(this, DoorOpenSound);
	}
	UpdateDoors(Progress(Elapsed, TurnEnd, DoorOpenTime));

	// 3) 문이 열리는 중에 출발해 문 밖으로 전진
	const float Dolly = EaseInOut(Progress(Elapsed, DollyStart, DollyTime));
	Camera->SetActorLocationAndRotation(CameraStartLocation + DollyDirection * (DollyDistance * Dolly), Rotation);

	// 4) 전진 끝에 맞춰 검은 화면
	if (!bFadeStarted && Elapsed >= DollyEnd - FadeOutTime)
	{
		StartFade();
	}

	if (Elapsed >= DollyEnd)
	{
		bPlaying = false;
		SetActorTickEnabled(false);
	}
}
