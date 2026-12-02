#include "NPC/TBNPCBase.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "NiagaraComponent.h"
#include "TBGameplayTags.h"
#include "UI/TBNameplateWidget.h"

ATBNPCBase::ATBNPCBase()
{
	PrimaryActorTick.bCanEverTick = false;

	// 캡슐: 루트 + 탐지/충돌 담당 (사람 크기)
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	SetRootComponent(Capsule);
	Capsule->InitCapsuleSize(34.0f, 88.0f);
	Capsule->SetCollisionProfileName(TEXT("BlockAllDynamic"));   // Visibility Block 포함

	// 메시: 외형만, 캡슐 바닥에 발이 닿도록 반높이만큼 내림
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));

	// 상태 이펙트: 메시에 붙이고 꺼둔 채 시작 (켜는 판단은 자식 NPC가 함)
	StateEffect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("StateEffect"));
	StateEffect->SetupAttachment(Mesh);
	StateEffect->SetAutoActivate(false);

	// 이름표: Screen 공간이라 화면 위에 덧그림 → 복제 없이 각 머신이 자기 카메라 기준으로 그림
	// 아래 가운데(Pivot 0.5, 1)를 머리 위 지점에 맞춤. 높이는 BeginPlay에서 메시 크기로 계산
	Nameplate = CreateDefaultSubobject<UWidgetComponent>(TEXT("Nameplate"));
	Nameplate->SetupAttachment(Mesh);
	Nameplate->SetWidgetSpace(EWidgetSpace::Screen);
	Nameplate->SetDrawAtDesiredSize(true);
	Nameplate->SetPivot(FVector2D(0.5f, 1.0f));
	Nameplate->SetWidgetClass(UTBNameplateWidget::StaticClass());
	Nameplate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Nameplate->SetRelativeLocation(FVector(0.0f, 0.0f, 200.0f));

	InteractPrompt = FText::FromString(TEXT("상호작용"));
}

void ATBNPCBase::BeginPlay()
{
	Super::BeginPlay();   // 여기서 컴포넌트들의 BeginPlay가 돌며 Nameplate 위젯이 생성됨

	if (!Nameplate)
	{
		return;
	}

	// 이름이 없거나 화면이 없는 데디케이티드 서버면 이름표 끔
	if (NameplateName.IsEmpty() || IsRunningDedicatedServer())
	{
		Nameplate->SetVisibility(false);
		return;
	}

	Nameplate->InitWidget();   // 이미 만들어졌으면 아무것도 안 함
	if (UTBNameplateWidget* Widget = Cast<UTBNameplateWidget>(Nameplate->GetUserWidgetObject()))
	{
		Widget->SetNameplate(NameplateRole, NameplateName, NameplateTitle);
	}

	// NPC마다 키가 달라서 메시 바운드 꼭대기 + 여유 높이에 둠 (애니메이션이 아닌 기본 자세 기준)
	if (Mesh && Mesh->GetSkinnedAsset())
	{
		const FBoxSphereBounds MeshBounds = Mesh->CalcBounds(Mesh->GetComponentTransform());
		const float TopZ = MeshBounds.Origin.Z + MeshBounds.BoxExtent.Z;
		const FVector ActorLocation = GetActorLocation();
		Nameplate->SetWorldLocation(FVector(ActorLocation.X, ActorLocation.Y, TopZ + NameplateHeadOffset));
	}
}

bool ATBNPCBase::CanInteract_Implementation(AActor* InteractInstigator) const
{
	return bCanInteract;
}

void ATBNPCBase::Interact_Implementation(AActor* InteractInstigator)
{
	// [서버] 기본: 바꿀 게임 상태 없음 → 자식이 override
}

void ATBNPCBase::InteractLocal_Implementation(AActor* InteractInstigator)
{
	// [상호작용한 클라] 기본: 로컬 반응 없음 → 필요한 자식만 override
	PlayReactMontage();
}

FText ATBNPCBase::GetInteractPrompt_Implementation() const
{
	return InteractPrompt;
}

UAnimMontage* ATBNPCBase::GetInteractMontage_Implementation() const
{
	return InteractMontage;
}

UAnimMontage* ATBNPCBase::GetInteractFirstPersonMontage_Implementation() const
{
	return InteractFirstPersonMontage;
}

FGameplayTag ATBNPCBase::GetInteractionAbilityTag_Implementation(AActor* InteractInstigator) const
{
	return TBGameplayTags::Ability_Interaction_Instant;
}
void ATBNPCBase::PlayReactMontage()
{
	if (!ReactMontage || !Mesh)
	{
		return;
	}

	// 몽타주는 ABP의 Slot 노드를 통해서만 재생됨 → AnimInstance(ABP)가 있어야 함
	UAnimInstance* AnimInstance = Mesh->GetAnimInstance();
	if (!AnimInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[NPC] %s: ABP가 없어 반응 몽타주를 재생할 수 없음"), *GetName());
		return;
	}

	// 연타해도 처음부터 다시 튀지 않게, 재생 중이면 무시
	if (AnimInstance->Montage_IsPlaying(ReactMontage))
	{
		return;
	}

	AnimInstance->Montage_Play(ReactMontage);
}

float ATBNPCBase::PlayCinematicMontage(UAnimMontage* Montage)
{
	UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (!Montage || !AnimInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[NPC] %s: 연출 몽타주 또는 ABP가 없어 재생하지 못함"), *GetName());
		return 0.0f;
	}

	// 반응 몽타주(AM_Ready 등)가 재생 중이어도 연출이 우선
	return AnimInstance->Montage_Play(Montage);
}

void ATBNPCBase::SetNameplateVisible(bool bVisible)
{
	if (Nameplate)
	{
		Nameplate->SetVisibility(bVisible && !NameplateName.IsEmpty());
	}
}

void ATBNPCBase::SetStateEffectActive(bool bActive)
{
	// 같은 상태로 다시 Activate하면 이펙트가 처음부터 재시작되므로 바뀔 때만 처리
	if (!StateEffect || bStateEffectActive == bActive)
	{
		return;
	}
	bStateEffectActive = bActive;

	if (bActive)
	{
		StateEffect->Activate(true);
		UGameplayStatics::PlaySoundAtLocation(this, StateEffectSound, StateEffect->GetComponentLocation());
	}
	else
	{
		// 새 입자만 멈추고 남은 불길은 자연스럽게 사그라짐
		StateEffect->Deactivate();
	}
}
