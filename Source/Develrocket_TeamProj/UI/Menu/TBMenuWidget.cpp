#include "UI/Menu/TBMenuWidget.h"

#include "UI/TBButtonSoundStyle.h"
#include "UObject/ConstructorHelpers.h"

UTBMenuWidget::UTBMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTBButtonSoundStyle> DefaultStyle(
		TEXT("/Game/_Game/Audio/UI/DA_ButtonSounds_Default.DA_ButtonSounds_Default"));
	ButtonSoundStyle = DefaultStyle.Object;
}

void UTBMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ButtonSoundStyle)
	{
		ButtonSoundStyle->ApplyTo(*this);
	}
}
