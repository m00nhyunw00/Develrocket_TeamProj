#include "UI/TBNameplateWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

UTBNameplateWidget::UTBNameplateWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static const ConstructorHelpers::FObjectFinder<UFont> Header(
		TEXT("/Game/_Game/Blueprints/UI/Fonts/Cinzel-Bold_Font.Cinzel-Bold_Font"));
	static const ConstructorHelpers::FObjectFinder<UFont> Body(
		TEXT("/Game/_Game/Blueprints/UI/Fonts/NotoSerifKR-Regular_Font.NotoSerifKR-Regular_Font"));
	HeaderFont = Header.Object;
	TitleFont = Body.Object;
}

void UTBNameplateWidget::SetNameplate(const FText& InRole, const FText& InName, const FText& InTitle)
{
	Role = InRole;
	Name = InName;
	Title = InTitle;
	ApplyTexts();
}

TSharedRef<SWidget> UTBNameplateWidget::RebuildWidget()
{
	// WBP에서 직접 배치한 경우(루트가 있음)는 그대로 사용, 순수 C++ 생성이면 기본 배치를 만듦
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	ApplyTexts();
	return Super::RebuildWidget();
}

void UTBNameplateWidget::BuildDefaultLayout()
{
	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	auto MakeLine = [this, Root](FName LineName, UFont* Font, int32 FontSize, const FLinearColor& Color)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), LineName);
		Text->SetFont(Font ? FSlateFontInfo(Font, FontSize) : FCoreStyle::GetDefaultFontStyle("Bold", FontSize));
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetJustification(ETextJustify::Center);
		Text->SetShadowOffset(FVector2D(1.5f, 1.5f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));

		UVerticalBoxSlot* LineSlot = Root->AddChildToVerticalBox(Text);
		LineSlot->SetHorizontalAlignment(HAlign_Center);
		return Text;
	};

	// 위에서부터 역할(작게) → 이름(크게) → 칭호(작게)
	RoleText = MakeLine(TEXT("RoleText"), HeaderFont, 13, RoleColor);
	NameText = MakeLine(TEXT("NameText"), HeaderFont, 22, NameColor);
	TitleText = MakeLine(TEXT("TitleText"), TitleFont, 12, TitleColor);
}

void UTBNameplateWidget::ApplyTexts()
{
	// 빈 줄은 자리도 차지하지 않게 접음 (예: 칭호가 없는 NPC)
	auto Apply = [](UTextBlock* Text, const FText& Value)
	{
		if (!Text)
		{
			return;
		}
		Text->SetText(Value);
		Text->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	};

	Apply(RoleText, Role);
	Apply(NameText, Name);
	Apply(TitleText, Title);
}
