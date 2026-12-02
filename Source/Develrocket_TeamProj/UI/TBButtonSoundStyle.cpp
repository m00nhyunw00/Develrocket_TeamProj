#include "UI/TBButtonSoundStyle.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"

void UTBButtonSoundStyle::ApplyTo(UUserWidget& Widget) const
{
	if (!Widget.WidgetTree)
	{
		return;
	}

	Widget.WidgetTree->ForEachWidget([this](UWidget* Child)
	{
		UButton* Button = Cast<UButton>(Child);
		if (!Button)
		{
			return;
		}
		FButtonStyle Style = Button->GetStyle();
		if (!Style.HoveredSlateSound.GetResourceObject())
		{
			Style.HoveredSlateSound = HoveredSound;
		}
		if (!Style.PressedSlateSound.GetResourceObject())
		{
			Style.PressedSlateSound = PressedSound;
		}
		Button->SetStyle(Style);
	});
}
