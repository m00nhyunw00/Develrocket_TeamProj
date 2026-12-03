// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBDialogueWidget.generated.h"

class USoundBase;
class UAudioComponent;

class UTextBlock;
class UWidgetAnimation;

/**
 * 자막 대화 위젯 (로컬 전용)
 * - 화자(Speaker)와 청자(Listener) 거리가 CloseDistance를 넘으면 스스로 닫힘
 * - 대화 중 진행 키는 위젯이 먼저 받아서 게임(상호작용 GA)으로 넘어가지 않게함
 */
UCLASS(Abstract)
class DEVELROCKET_TEAMPROJ_API UTBDialogueWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	// 대화 시작: 화자, 청자, 대사 목록
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void StartDialogue(AActor* InSpeaker, AActor* InListener, const TArray<FText>& InLines);

	// 줄별 음성 (StartDialogue 전에 호출, 같은 인덱스의 대사와 함께 재생. 비어 있으면 자막만)
	void SetLineVoices(const TArray<TObjectPtr<USoundBase>>& InVoices);
	
	// 다음 줄 (마지막이면 닫기)
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void AdvanceLine();
	
	// 닫기 연출 후 제거 + 입력 복구
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void CloseDialogue();

	// 컷신 자막: 입력 모드·거리 검사 없이 외부(엔딩 디렉터)가 시간에 맞춰 한 줄씩 표시
	// 첫 호출에서 열기 연출, 이후 호출마다 줄 교체 연출. 끝낼 때는 CloseDialogue
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void ShowCinematicLine(const FText& Line, USoundBase* Voice = nullptr);
	
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	
	// WBP 연결 -------------------------
	
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DialogueText;
	
	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> Anim_Open;
	
	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> Anim_LineFadeIn;
	
	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> Anim_Close;
	
	// 설정 -----------------------------
	
	// 이 거리 이상 멀어지면 대화 종료 
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue", meta = (ClampMin = "0.0", Units = "cm"))
	float CloseDistance = 450.0f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue", meta = (ClampMin = "0.05", Units = "s"))
	float DistanceCheckInterval = 0.2f;

	// 대사 음성 볼륨 배율 (1 = 원본). LoreNPC 대화와 로비 엔딩 대사에 공통 적용
	UPROPERTY(EditDefaultsOnly, Category = "Dialogue", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float VoiceVolumeMultiplier = 2.0f;

private:
	void ShowCurrentLine();

	// 현재 줄 음성 재생 / 정지 (넘기면 이전 음성을 끊고 바로 다음 음성)
	void PlayCurrentVoice();
	void StopVoice();
	void CheckDistance();
	void RestoreGameInput();

	// 대사를 넘기는 키인지: 고정 키(C·Space·Enter) + 플레이어 상호작용 액션에 매핑된 키
	bool IsAdvanceKey(const FKey& Key) const;
	
	// 동적 델리게이트에 바인딩
	UFUNCTION()
	void HandleCloseAnimFinished();
	
	TWeakObjectPtr<AActor> Speaker;
	TWeakObjectPtr<AActor> Listener;
	
	TArray<FText> Lines;

	// Lines와 같은 인덱스의 음성
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Voices;

	// 재생 중인 음성 (넘기거나 닫을 때 정지)
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> VoiceComponent;
	int32 CurrentIndex = INDEX_NONE;
	
	// 거리 초과와 마지막 줄 넘김이 겹쳐도 한번만 닫히게
	bool bIsClosing = false;

	// 컷신 자막 모드 (키 입력으로 넘기거나 닫지 않음)
	bool bCinematic = false;

	FTimerHandle DistanceTimerHandle;
	

};
