#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/TBSkillUIInfo.h"
#include "Data/TBGuideEntry.h"
#include "TBCharacterClassData.generated.h"

class ATBPlayer;
class UGameplayAbility;
class UGameplayEffect;
class UTexture2D;
class UTBPlayerHUDWidget;

// 직업 하나의 고정 데이터 (런타임에 수정하지 않는 읽기 전용 에셋)
UCLASS(BlueprintType)
class DEVELROCKET_TEAMPROJ_API UTBCharacterClassData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// 표시 ----------------------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Display")
	FText DisplayName;

	// 작은 아이콘 (준비 목록·HUD용, 256x256)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Display")
	TObjectPtr<UTexture2D> Icon;

	// 직업 선택 카드용 큰 그림 (2:3 세로)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Display")
	TObjectPtr<UTexture2D> Portrait;

	// 폰 ----------------------
	UPROPERTY(EditDefaultsOnly, Category = "Pawn")
	TSubclassOf<ATBPlayer> PawnClass;

	// GAS ----------------------
	UPROPERTY(EditDefaultsOnly, Category = "GAS")
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;

	// 직업별 초기 체력·탄약 (비우면 PlayerState 값 사용)
	UPROPERTY(EditDefaultsOnly, Category = "GAS")
	TSubclassOf<UGameplayEffect> InitialBloodEffect;

	// 직업별 기본 공격 쿨다운 (비우면 PlayerState 값 사용)
	UPROPERTY(EditDefaultsOnly, Category = "PrimaryAttack")
	TSubclassOf<UGameplayEffect> PrimaryAttackCooldownEffectClass;

	// 피해량 ----------------------
	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float PrimaryAttackDamage = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float SecondaryAttackDamage = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float MobilityAttackDamage = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float MeleeAttackDamage = 20.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float Skill1Damage = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float Skill2Damage = 0.0f;

	// 기본 공격 ----------------------
	UPROPERTY(EditDefaultsOnly, Category = "PrimaryAttack", meta = (ClampMin = "1.0"))
	float PrimaryAttackRange = 10000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "PrimaryAttack", meta = (ClampMin = "0.01"))
	float PrimaryAttackInterval = 0.1f;

	// 정밀 조준 중 기본 공격 간격에 적용할 배율
	UPROPERTY(EditDefaultsOnly, Category = "PrimaryAttack", meta = (ClampMin = "1.0"))
	float AimPrimaryAttackIntervalMultiplier = 1.0f;
	
	// UI ----------------------
	// 직업별 HUD 위젯 (탄약·조준점 등이 직업마다 다름). 비우면 BP_TBPlayerHUD의 HUDWidgetClass 사용
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UTBPlayerHUDWidget> HUDWidgetClass;

	// HUD 스킬 슬롯 목록 (배열 순서 = 화면 왼쪽부터 슬롯 순서)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TArray<FTBSkillUIInfo> Skills;
	
	// 가이드 ----------------------
	// 가이드 화면 상단 직업 소개
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide", meta = (MultiLine = true))
	FText GuideSummary;

	// 가이드 항목 목록 (배열 순서 = 화면 위에서부터 표시 순서)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Guide")
	TArray<FTBGuideEntry> GuideEntries;
};
