#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBNameplateWidget.generated.h"

class UTextBlock;
class UFont;

/**
 * NPC 머리 위 이름표 (역할 / 이름 / 칭호 3줄, 빈 줄은 접힘)
 * - NPC의 Screen 공간 WidgetComponent가 띄움 → 각 머신 화면에만 그려지고, 거리와 상관없이 같은 크기
 * - WBP 없이도 동작하도록 텍스트를 C++에서 생성. WBP로 상속해 RoleText/NameText/TitleText를 직접 배치하면 그걸 사용
 */
UCLASS()
class DEVELROCKET_TEAMPROJ_API UTBNameplateWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTBNameplateWidget(const FObjectInitializer& ObjectInitializer);

	// 표시할 문구 지정 (위젯이 아직 만들어지기 전이면 보관했다가 만들 때 적용)
	void SetNameplate(const FText& InRole, const FText& InName, const FText& InTitle);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	// 예: <게임 시작>
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	// 예: 세바
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	// 예: 레이디 오필리아의 하수인
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	// 역할·이름 글꼴 (기본: Cinzel Bold, 한글은 NotoSerifKR Bold로 대체 표시)
	UPROPERTY(EditAnywhere, Category = "Nameplate")
	TObjectPtr<UFont> HeaderFont;

	// 칭호 글꼴 (기본: NotoSerifKR Regular)
	UPROPERTY(EditAnywhere, Category = "Nameplate")
	TObjectPtr<UFont> TitleFont;

	UPROPERTY(EditAnywhere, Category = "Nameplate")
	FLinearColor RoleColor = FLinearColor(0.85f, 0.62f, 0.30f);   // 바랜 금색

	UPROPERTY(EditAnywhere, Category = "Nameplate")
	FLinearColor NameColor = FLinearColor(0.95f, 0.92f, 0.88f);   // 상아색

	UPROPERTY(EditAnywhere, Category = "Nameplate")
	FLinearColor TitleColor = FLinearColor(0.62f, 0.12f, 0.12f);  // 검붉은색

private:
	void BuildDefaultLayout();
	void ApplyTexts();

	FText Role;
	FText Name;
	FText Title;
};
