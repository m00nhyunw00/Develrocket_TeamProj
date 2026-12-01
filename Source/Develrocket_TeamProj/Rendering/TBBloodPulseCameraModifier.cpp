#include "Rendering/TBBloodPulseCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Character/Player/TBPlayer.h"
#include "Engine/Scene.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/TBOutlineSubsystem.h"
#include "RHITypes.h"

void UTBBloodPulseCameraModifier::ModifyPostProcess(float DeltaTime, float& BlendWeight, FPostProcessSettings& Settings)
{
	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	ATBPlayer* Viewer = Controller && Controller->GetLocalPlayer() ? Controller->GetPawn<ATBPlayer>() : nullptr;
	if (!IsValid(Viewer) || CameraOwner->GetViewTarget() != Viewer || Viewer->IsDead()) return;

	if (Viewer->BloodPulseExpansionSeconds > 0.0f && Viewer->BloodPulseMaterialInstance)
	{
		Settings.AddBlendable(Viewer->BloodPulseMaterialInstance.Get(), 1.0f);
		BlendWeight = 1.0f;
	}

	UTBOutlineSubsystem* Subsystem = UWorld::GetSubsystem<UTBOutlineSubsystem>(Viewer->GetWorld());
	if (Subsystem && Subsystem->GetViewStyles(Viewer, ViewStyles) && UpdateOutlineMaterial(*Subsystem))
	{
		Settings.AddBlendable(OutlineMID.Get(), 1.0f);
		BlendWeight = 1.0f;
	}
}

bool UTBBloodPulseCameraModifier::UpdateOutlineMaterial(UTBOutlineSubsystem& Subsystem)
{
	constexpr int32 StencilCount = UTBOutlineSubsystem::StencilCount;
	if (!OutlineMID)
	{
		if (!Subsystem.GetOutlineMaterial()) return false;
		StyleTexture = UTexture2D::CreateTransient(StencilCount, 1, PF_FloatRGBA);
		if (!StyleTexture) return false;
		StyleTexture->NeverStream = true;
		StyleTexture->SRGB = false;
		StyleTexture->Filter = TF_Nearest;
		StyleTexture->AddressX = TA_Clamp;
		StyleTexture->AddressY = TA_Clamp;
		StyleTexture->UpdateResource();

		OutlineMID = UMaterialInstanceDynamic::Create(Subsystem.GetOutlineMaterial(), this);
		if (!OutlineMID) return false;
		OutlineMID->SetTextureParameterValue(TEXT("OutlineStyles"), StyleTexture);
	}

	constexpr uint32 Pitch = StencilCount * sizeof(FFloat16Color);
	if (UploadedStyles.Num() == StencilCount && FMemory::Memcmp(UploadedStyles.GetData(), ViewStyles.GetData(), Pitch) == 0)
	{
		return true;
	}

	float MaxRadius = 0.0f;
	for (const FFloat16Color& Style : ViewStyles)
	{
		MaxRadius = FMath::Max(MaxRadius, FMath::Abs(Style.A.GetFloat()));
	}
	OutlineMID->SetScalarParameterValue(TEXT("OutlineMaxRadius"), MaxRadius);

	uint8* Pixels = static_cast<uint8*>(FMemory::Malloc(Pitch));
	FMemory::Memcpy(Pixels, ViewStyles.GetData(), Pitch);
	static const FUpdateTextureRegion2D Region(0, 0, 0, 0, StencilCount, 1);
	StyleTexture->UpdateTextureRegions(0, 1, &Region, Pitch, sizeof(FFloat16Color), Pixels,
		[](uint8* Data, const FUpdateTextureRegion2D*) { FMemory::Free(Data); });
	UploadedStyles = ViewStyles;
	return true;
}
