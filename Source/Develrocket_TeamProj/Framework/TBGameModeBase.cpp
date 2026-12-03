#include "Framework/TBGameModeBase.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "TBGameplayTags.h"
#include "Character/Player/TBPlayer.h"
#include "Data/TBCharacterClassData.h"
#include "Engine/GameInstance.h"
#include "Framework/TBClassSelectionSubsystem.h"
#include "Framework/TBPlayerState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

FTBSeamlessTravelPlayerEvent ATBGameModeBase::SeamlessTravelPlayerEvent;

ATBGameModeBase::ATBGameModeBase()
{
	// 로비 ↔ 전장 이동 시 넷 드라이버를 유지
	// (하드 이동은 Steam 소켓이 비동기로 닫히는 동안 같은 P2P 포트로 다시 Listen하다 실패함)
	// 메인 메뉴 GameMode는 이 클래스를 상속하지 않으므로 메뉴 → 로비 이동은 기존대로 하드 이동
	bUseSeamlessTravel = true;
}

UClass* ATBGameModeBase::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	const ATBPlayerState* PS = InController ? InController->GetPlayerState<ATBPlayerState>() : nullptr;
	const UTBCharacterClassData* ClassData = PS ? PS->GetClassData() : nullptr;

	if (ClassData && ClassData->PawnClass)
	{
		return ClassData->PawnClass.Get();
	}

	// 직업 데이터가 없으면 GameMode에 지정된 기본 폰
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}

FString ATBGameModeBase::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
	const FString& Options, const FString& Portal)
{
	const FString Result = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	// 로비는 매번 직업을 새로 고름 → 전장에서 돌아와도 이전 직업을 복원하지 않음
	// (복원하면 직업 선택 창이 '다시 열기'로 판단해 닫기 버튼을 보여 주고, 로비 목록과 직업이 어긋남)
	if (bApplyLobbyRules)
	{
		return Result;
	}

	// PlayerState는 생성됨, 폰은 아직 없음
	// 여기서 직업을 넣으면 이후 RestartPlayer가 해당 직업 폰으로 스폰
	RestoreSelectedClass(NewPlayerController, UniqueId);

	return Result;
}

void ATBGameModeBase::InitSeamlessTravelPlayer(AController* NewController)
{
	// 새 PlayerController·PlayerState가 만들어지고 이전 PlayerState 값(UniqueId 등)이 복사된 뒤 호출됨
	Super::InitSeamlessTravelPlayer(NewController);

	// 로비는 매번 직업을 새로 고름 (InitNewPlayer와 같은 규칙)
	if (bApplyLobbyRules)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(NewController);
	const APlayerState* PS = PC ? PC->GetPlayerState<APlayerState>() : nullptr;
	if (PS)
	{
		RestoreSelectedClass(PC, PS->GetUniqueId());
	}
}

void ATBGameModeBase::HandleSeamlessTravelPlayer(AController*& C)
{
	// Super 안에서 컨트롤러가 새로 바뀌므로 C는 호출 후의 값을 사용
	Super::HandleSeamlessTravelPlayer(C);

	if (APlayerController* PC = Cast<APlayerController>(C))
	{
		SeamlessTravelPlayerEvent.Broadcast(this, PC);
	}
}

void ATBGameModeBase::RestoreSelectedClass(APlayerController* PlayerController, const FUniqueNetIdRepl& UniqueId) const
{
	const UTBClassSelectionSubsystem* Selection = GetGameInstance()->GetSubsystem<UTBClassSelectionSubsystem>();
	ATBPlayerState* PS = PlayerController ? PlayerController->GetPlayerState<ATBPlayerState>() : nullptr;
	if (!Selection || !PS)
	{
		return;
	}

	// 보관된 직업이 없으면 기본 직업 유지 (로비를 거치지 않은 단독 실행 등)
	if (const UTBCharacterClassData* ClassData = Selection->FindSelection(UniqueId))
	{
		PS->SetSelectedClassData(ClassData);
		UE_LOG(LogTemp, Log, TEXT("[ClassSelection] 복원: %s → %s"), *PS->GetPlayerName(), *ClassData->GetName());
	}
}

void ATBGameModeBase::RespawnPlayerInPlace(APlayerController* PlayerController)
{
	if (!IsValid(PlayerController))
	{
		return;
	}

	APawn* OldPawn = PlayerController->GetPawn();
	if (!OldPawn)
	{
		RestartPlayer(PlayerController);
		return;
	}

	// 같은 자리, 보던 방향 그대로
	FTransform SpawnTransform = OldPawn->GetActorTransform();
	SpawnTransform.SetRotation(FRotator(0.0f, PlayerController->GetControlRotation().Yaw, 0.0f).Quaternion());

	// 기존 폰을 먼저 없애야 같은 위치에 캡슐이 겹치지 않음
	PlayerController->UnPossess();
	OldPawn->Destroy();

	// GetDefaultPawnClassForController가 새 PawnClass를 반환 → Possess 시 GAS 재초기화
	RestartPlayerAtTransform(PlayerController, SpawnTransform);

	if (!PlayerController->GetPawn())
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBGameMode] 제자리 스폰 실패, PlayerStart로 재시도"));
		RestartPlayer(PlayerController);
	}
}

void ATBGameModeBase::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	if (!bApplyLobbyRules)
	{
		return;
	}

	// 플레이어 ASC는 PlayerState 소유라 폰이 바뀌어도 유지됨 → Add 대신 Set으로 개수를 1로 고정해 중복 누적 방지
	// TagOnly: 클라에도 복제되어 예측 실행(재장전 CheckCost 등)에서도 같은 판정
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PlayerPawn);
	if (!ASC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TBGameMode] 로비 규칙 적용 실패, ASC 없음: %s"), *GetNameSafe(PlayerPawn));
		return;
	}

	// State.Invulnerable은 리스폰 무적 GE도 쓰는 태그라 직접 개수를 건드리지 않고, 로비 전용 태그 하나만 부여
	// (피격 무시는 ATBCharacterBase::ReceiveAttackHit에서 State.Lobby도 검사)
	ASC->SetLooseGameplayTagCount(TBGameplayTags::State_Lobby, 1, EGameplayTagReplicationState::TagOnly);
	UE_LOG(LogTemp, Log, TEXT("[TBGameMode] 로비 규칙 적용: %s"), *GetNameSafe(PlayerPawn));
}
