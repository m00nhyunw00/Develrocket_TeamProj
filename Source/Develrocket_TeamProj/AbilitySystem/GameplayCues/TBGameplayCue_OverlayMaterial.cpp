#include "AbilitySystem/GameplayCues/TBGameplayCue_OverlayMaterial.h"

#include "Components/MeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"

ATBGameplayCue_OverlayMaterial::ATBGameplayCue_OverlayMaterial(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	// 큐 제거 직후 GAS가 큐 액터를 회수하도록 설정
	bAutoDestroyOnRemove = true;
	AutoDestroyDelay = 0.0f;
}

bool ATBGameplayCue_OverlayMaterial::WhileActive_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	Super::WhileActive_Implementation(MyTarget, Parameters);

	if (!IsValid(MyTarget) || !IsValid(OverlayMaterial) || GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	// 같은 큐가 다시 활성화되면 이미 저장한 원래 오버레이를 덮어쓰지 않음
	if (!CoatedMeshes.IsEmpty())
	{
		return true;
	}

	if (AddedSound)
	{
		UGameplayStatics::PlaySoundAtLocation(MyTarget, AddedSound, MyTarget->GetActorLocation());
	}

	// 몸·1인칭 팔·총을 모두 칠하고, 누구에게 보일지는 각 메시의 기존 가시성 설정을 따름
	TInlineComponentArray<UMeshComponent*> Meshes(MyTarget);
	for (UMeshComponent* Mesh : Meshes)
	{
		CoatedMeshes.Add(Mesh);
		PreviousOverlays.Add(Mesh->GetOverlayMaterial());
		Mesh->SetOverlayMaterial(OverlayMaterial);

		// TODO(임시 진단): 1인칭 코팅 미표시 원인 확인 후 삭제
		const APawn* TargetPawn = Cast<APawn>(MyTarget);
		UE_LOG(LogTemp, Warning, TEXT("[Coat] NetMode=%d Target=%s Local=%d Mesh=%s OnlyOwnerSee=%d Visible=%d Overlay=%s"),
			static_cast<int32>(GetNetMode()),
			*GetNameSafe(MyTarget),
			TargetPawn ? static_cast<int32>(TargetPawn->IsLocallyControlled()) : -1,
			*Mesh->GetName(),
			static_cast<int32>(Mesh->bOnlyOwnerSee),
			static_cast<int32>(Mesh->IsVisible()),
			*GetNameSafe(Mesh->GetOverlayMaterial()));
	}

	return !CoatedMeshes.IsEmpty();
}

bool ATBGameplayCue_OverlayMaterial::OnRemove_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters)
{
	// TODO(임시 진단): 1인칭 코팅 미표시 원인 확인 후 삭제
	UE_LOG(LogTemp, Warning, TEXT("[Coat] OnRemove NetMode=%d Target=%s Coated=%d"),
		static_cast<int32>(GetNetMode()), *GetNameSafe(MyTarget), CoatedMeshes.Num());

	// 실제로 코팅했던 화면에서만 해제음 (전용 서버·중복 제거 제외)
	if (RemovedSound && !CoatedMeshes.IsEmpty() && IsValid(MyTarget))
	{
		UGameplayStatics::PlaySoundAtLocation(MyTarget, RemovedSound, MyTarget->GetActorLocation());
	}

	RestoreOverlays();
	Super::OnRemove_Implementation(MyTarget, Parameters);
	return true;
}

void ATBGameplayCue_OverlayMaterial::RestoreOverlays()
{
	for (int32 Index = 0; Index < CoatedMeshes.Num(); ++Index)
	{
		UMeshComponent* Mesh = CoatedMeshes[Index].Get();
		// 부활로 사라진 폰은 건너뛰고, 그사이 다른 기능이 바꾼 오버레이는 건드리지 않음
		if (IsValid(Mesh) && Mesh->GetOverlayMaterial() == OverlayMaterial)
		{
			Mesh->SetOverlayMaterial(PreviousOverlays[Index]);
		}
	}

	CoatedMeshes.Reset();
	PreviousOverlays.Reset();
}

bool ATBGameplayCue_OverlayMaterial::Recycle()
{
	RestoreOverlays();
	return Super::Recycle();
}

void ATBGameplayCue_OverlayMaterial::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreOverlays();
	Super::EndPlay(EndPlayReason);
}
