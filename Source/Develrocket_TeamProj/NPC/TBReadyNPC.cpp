#include "NPC/TBReadyNPC.h"

#include "Framework/TBLobbyManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"

ATBReadyNPC::ATBReadyNPC()
{
	InteractPrompt = FText::FromString(TEXT("준비 / 준비 취소"));

	// 이름표 기본값 (레벨 인스턴스·BP에서 바꿀 수 있음)
	NameplateRole = FText::FromString(TEXT("<게임 준비/취소>"));
	NameplateName = FText::FromString(TEXT("로그"));
	NameplateTitle = FText::FromString(TEXT("레이디 오필리아의 하수인"));
}

void ATBReadyNPC::BeginPlay()
{
	Super::BeginPlay();

	// 준비 목록 변경 알림 구독 (서버는 NotifyChanged, 클라는 OnRep_Entries에서 방송됨)
	if (ATBLobbyManager* Manager = FindLobbyManager())
	{
		Manager->OnLobbyChangedEvent.AddUObject(this, &ThisClass::HandleLobbyChanged);
	}

	// 구독 전에 이미 바뀐 상태가 있을 수 있으니 시작 시 한 번 맞춤
	HandleLobbyChanged();
}

void ATBReadyNPC::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATBLobbyManager* Manager = CachedLobbyManager.Get())
	{
		Manager->OnLobbyChangedEvent.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ATBReadyNPC::HandleLobbyChanged()
{
	// 이 머신의 플레이어 = 첫 번째 로컬 PC (데디케이티드 서버면 없음 → 꺼짐)
	const ATBLobbyManager* Manager = CachedLobbyManager.Get();
	const APlayerController* LocalPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APlayerState* LocalPlayerState = LocalPC ? LocalPC->PlayerState.Get() : nullptr;

	// 남의 준비 여부는 보지 않음 → 내가 준비완료일 때 내 화면에서만 불타오름
	SetStateEffectActive(Manager && LocalPlayerState && Manager->IsPlayerReady(LocalPlayerState));
}

void ATBReadyNPC::Interact_Implementation(AActor* InteractInstigator)
{
	// [서버] 상호작용한 Pawn → 그 플레이어의 PlayerState
	const APawn* InstigatorPawn = Cast<APawn>(InteractInstigator);
	APlayerState* PlayerState = InstigatorPawn ? InstigatorPawn->GetPlayerState() : nullptr;

	ATBLobbyManager* Manager = FindLobbyManager();
	if (!Manager || !PlayerState)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ReadyNPC] Manager 또는 PlayerState 없음 (Instigator: %s)"),
			*GetNameSafe(InteractInstigator));
		return;
	}

	// 판정과 상태 변경은 매니저가 담당
	Manager->ToggleReady(PlayerState);
}

ATBLobbyManager* ATBReadyNPC::FindLobbyManager()
{
	if (!CachedLobbyManager.IsValid())
	{
		CachedLobbyManager = Cast<ATBLobbyManager>(
			UGameplayStatics::GetActorOfClass(this, ATBLobbyManager::StaticClass()));
	}
	return CachedLobbyManager.Get();
}
