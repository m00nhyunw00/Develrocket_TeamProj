#include "NPC/TBStartGameNPC.h"

#include "Framework/TBLobbyManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

ATBStartGameNPC::ATBStartGameNPC()
{
	InteractPrompt = FText::FromString(TEXT("게임 시작"));

	// 이름표 기본값 (레벨 인스턴스·BP에서 바꿀 수 있음)
	NameplateRole = FText::FromString(TEXT("<게임 시작>"));
	NameplateName = FText::FromString(TEXT("세바"));
	NameplateTitle = FText::FromString(TEXT("레이디 오필리아의 하수인"));

	// 반응 몽타주를 Multicast로 모든 클라에 보내려면 복제 액터여야 함
	bReplicates = true;
}

void ATBStartGameNPC::BeginPlay()
{
	Super::BeginPlay();
	CachedLobbyManager = Cast<ATBLobbyManager>(UGameplayStatics::GetActorOfClass(this, ATBLobbyManager::StaticClass()));

	if (!CachedLobbyManager.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[StartGameNPC] LobbyManager not found"));
	}
	else
	{
		CachedLobbyManager->OnLobbyChangedEvent.AddUObject(this, &ThisClass::HandleLobbyChanged);
	}

	// 구독 전에 이미 전원 준비였을 수 있으니 시작 시 한 번 맞춤
	HandleLobbyChanged();
}

void ATBStartGameNPC::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATBLobbyManager* Manager = CachedLobbyManager.Get())
	{
		Manager->OnLobbyChangedEvent.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ATBStartGameNPC::HandleLobbyChanged()
{
	const ATBLobbyManager* Manager = CachedLobbyManager.Get();
	SetStateEffectActive(Manager && Manager->CanStartGame());
}

bool ATBStartGameNPC::CanInteract_Implementation(AActor* InteractInstigator) const
{
	// 부모 조건 (bCanInteract) 먼저
	if (!Super::CanInteract_Implementation(InteractInstigator))
	{
		return false;
	}

	// 호스트만
	if (!IsHostPawn(InteractInstigator))
	{
		return false;
	}

	// 시작 조건은 매니저가 판정
	const ATBLobbyManager* Manager = CachedLobbyManager.Get();
	return Manager && Manager->CanStartGame();
}

void ATBStartGameNPC::Interact_Implementation(AActor* InteractInstigator)
{
	// [서버] 클라 판정을 믿지 않고 다시 확인
	if (!IsHostPawn(InteractInstigator))
	{
		UE_LOG(LogTemp, Warning, TEXT("[StartGameNPC] 호스트가 아닌 요청 무시: %s"), *GetNameSafe(InteractInstigator));
		return;
	}

	ATBLobbyManager* Manager = CachedLobbyManager.Get();
	if (!Manager)
	{
		UE_LOG(LogTemp, Warning, TEXT("[StartGameNPC] LobbyManager 없음"));
		return;
	}

	// 인원/준비 조건은 StartGame 안에서 다시 검사
	// 통과하면 시작 컷신(두 NPC Recall 몽타주 → 쾅)이 모두에게 재생된 뒤 전장으로 이동
	Manager->StartGame();
}

void ATBStartGameNPC::InteractLocal_Implementation(AActor* InteractInstigator)
{
	// 부모의 로컬 재생은 호스트 화면에만 보이므로 호출하지 않음 (시작 컷신이 대신함)
}

bool ATBStartGameNPC::IsHostPawn(const AActor* InteractInstigator)
{
	const APawn* InstigatorPawn = Cast<APawn>(InteractInstigator);
	const APlayerController* PC = InstigatorPawn ? InstigatorPawn->GetController<APlayerController>() : nullptr;

	// 리슨 서버 호스트 = 이 머신에서 조종 중(Local) + 서버 권한(Authority)
	return PC && PC->IsLocalController() && PC->HasAuthority();
}