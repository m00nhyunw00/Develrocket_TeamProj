#include "UI/Dialogue/TBDialogueWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UI/TBInputMode.h"

#include "Animation/WidgetAnimation.h"
#include "Components/AudioComponent.h"
#include "Character/Player/TBPlayer.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void UTBDialogueWidget::StartDialogue(AActor* InSpeaker, AActor* InListener, const TArray<FText>& InLines)
{
	Speaker = InSpeaker;
	Listener = InListener;
	Lines = InLines;
	CurrentIndex = 0;
	bIsClosing = false;
	
	if (Lines.IsEmpty())
	{
		CloseDialogue();
		return;
	}
	
	if (Anim_Open)
	{
		PlayAnimation(Anim_Open);
	}
	ShowCurrentLine();
	
	// 입력 : 위젯이 키를 먼저 받고, 처리 안 한 키는 게임으로
	if (APlayerController* PC = GetOwningPlayer())
	{
		TBInputMode::SetGameAndUI(PC, TakeWidget());
	}
	
	// 거리 체크 시작
	GetWorld()->GetTimerManager().SetTimer(DistanceTimerHandle, this, &UTBDialogueWidget::CheckDistance, DistanceCheckInterval, true);
}

void UTBDialogueWidget::SetLineVoices(const TArray<TObjectPtr<USoundBase>>& InVoices)
{
	Voices = InVoices;
}

void UTBDialogueWidget::AdvanceLine()
{
	if (bIsClosing)
	{
		return;
	}
	
	++CurrentIndex;

	// 다음 줄이 없으면 담기, 있으면 표시
	if (!Lines.IsValidIndex(CurrentIndex))
	{
		CloseDialogue();
		return;
	}
	
	ShowCurrentLine();
}

void UTBDialogueWidget::CloseDialogue()
{
	// 중복 닫기 방지
	if (bIsClosing)
	{
		return;
	}
	bIsClosing = true;
	
	StopVoice();
	GetWorld()->GetTimerManager().ClearTimer(DistanceTimerHandle);
	RestoreGameInput();
	
	// 닫기 연출이 있으면 끝난 뒤 제거(HandleCloseAnimFinished), 없으면 즉시 제거
	if (Anim_Close)
	{
		PlayAnimation(Anim_Close);
	}
	else
	{
		RemoveFromParent();
	}
}

void UTBDialogueWidget::ShowCinematicLine(const FText& Line, USoundBase* Voice)
{
	if (bIsClosing)
	{
		return;
	}

	// 첫 줄이면 열기 연출 (입력 모드는 건드리지 않음 → 컷신이 입력을 관리)
	if (!bCinematic)
	{
		bCinematic = true;
		if (Anim_Open)
		{
			PlayAnimation(Anim_Open);
		}
	}

	Lines = { Line };
	Voices = { Voice };
	CurrentIndex = 0;
	ShowCurrentLine();
}

void UTBDialogueWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	
	// 키 입력을 받으려면 포커스를 받을 수 있어야 함
	SetIsFocusable(true);
	
	// 닫기 애니메이션이 끝나면 화면에서 제거
	if (Anim_Close)
	{
		FWidgetAnimationDynamicEvent OnCloseFinished;
		OnCloseFinished.BindDynamic(this, &UTBDialogueWidget::HandleCloseAnimFinished);
		BindToAnimationFinished(Anim_Close, OnCloseFinished);
	}
}

void UTBDialogueWidget::NativeDestruct()
{
	// 위젯이 사라진 뒤 타이머가 호출되지 않도록
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DistanceTimerHandle);
	}
	StopVoice();
	
	Super::NativeDestruct();
}

FReply UTBDialogueWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 컷신 자막은 시간에 맞춰 진행되므로 키로 넘기지 않음
	if (bCinematic)
	{
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}

	const FKey Key = InKeyEvent.GetKey();

	// 진행 키: 위젯이 삼켜서 상호작용 GA로 안 넘어가게
	if (IsAdvanceKey(Key))
	{
		AdvanceLine();
		return FReply::Handled();
	}

	// 대화 즉시 종료
	if (Key == EKeys::Escape)
	{
		CloseDialogue();
		return FReply::Handled();
	}

	// 나머지(WASD 등)는 게임으로 흘려보냄 → 걸어서 멀어질 수 있음
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}
void UTBDialogueWidget::ShowCurrentLine()
{
	if (!DialogueText || !Lines.IsValidIndex(CurrentIndex))
	{
		return;
	}
	
	DialogueText->SetText(Lines[CurrentIndex]);
	PlayCurrentVoice();
	
	if (Anim_LineFadeIn)
	{
		PlayAnimation(Anim_LineFadeIn);
	}
}

void UTBDialogueWidget::PlayCurrentVoice()
{
	// 이전 줄 음성이 남아 있으면 끊고 이번 줄 음성으로 교체
	StopVoice();

	USoundBase* Voice = Voices.IsValidIndex(CurrentIndex) ? Voices[CurrentIndex].Get() : nullptr;
	if (Voice)
	{
		// 자막과 같은 로컬 2D 재생, 정지할 수 있도록 컴포넌트로 받음
		VoiceComponent = UGameplayStatics::SpawnSound2D(this, Voice, VoiceVolumeMultiplier);
	}
}

void UTBDialogueWidget::StopVoice()
{
	if (VoiceComponent)
	{
		VoiceComponent->Stop();
		VoiceComponent = nullptr;
	}
}

void UTBDialogueWidget::CheckDistance()
{
	const AActor* SpeakerActor = Speaker.Get();
	const AActor* ListenerActor = Listener.Get();
	
	// 화자나 청자가 사라졌으면 종료
	if (!SpeakerActor || !ListenerActor)
	{
		CloseDialogue();
		return;
	}
	
	// 제곱끼리 비교
	const float DistSq = FVector::DistSquared2D(SpeakerActor->GetActorLocation(), ListenerActor->GetActorLocation());
	
	if (DistSq > FMath::Square(CloseDistance))
	{
		CloseDialogue();
	}
}

bool UTBDialogueWidget::IsAdvanceKey(const FKey& Key) const
{
	if (Key == EKeys::C || Key == EKeys::SpaceBar || Key == EKeys::Enter)
	{
		return true;
	}

	// 상호작용 키(IMC에서 IA_Interact에 매핑된 키)로도 넘김
	// → 대화를 연 키로 계속 넘길 수 있고, IMC에서 키를 바꿔도 자동으로 따라감
	const APlayerController* PC = GetOwningPlayer();
	const ATBPlayer* Player = PC ? Cast<ATBPlayer>(PC->GetPawn()) : nullptr;
	const UInputAction* InteractAction = Player ? Player->GetInteractAction() : nullptr;
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem =
		LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;

	return InteractAction && InputSubsystem && InputSubsystem->QueryKeysMappedToAction(InteractAction).Contains(Key);
}

void UTBDialogueWidget::RestoreGameInput()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		TBInputMode::SetGameOnly(PC);
	}
}

void UTBDialogueWidget::HandleCloseAnimFinished()
{
	// 닫기 애니메이션이 끝난 뒤 화면에서 제거
	RemoveFromParent();
}

