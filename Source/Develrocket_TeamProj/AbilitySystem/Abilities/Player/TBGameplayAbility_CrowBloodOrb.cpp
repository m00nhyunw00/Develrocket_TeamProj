#include "AbilitySystem/Abilities/Player/TBGameplayAbility_CrowBloodOrb.h"

#include "Character/Monster/TBMonster.h"
#include "Character/Player/TBPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameplayEffect.h"
#include "Projectiles/TBProjectile.h"
#include "TBGameplayTags.h"

UTBGameplayAbility_CrowBloodOrb::UTBGameplayAbility_CrowBloodOrb()
{
    SetAssetTags(FGameplayTagContainer(TBGameplayTags::Ability_Combat_Skill2));
    AttackId = TBGameplayTags::Ability_Combat_Skill2;
    AllowedTargetClasses = { ATBPlayer::StaticClass(), ATBMonster::StaticClass() };
    bWaitForLaunchNotify = true;
}

bool UTBGameplayAbility_CrowBloodOrb::ValidateChargeConfiguration() const
{
    const UGameplayEffect* StunEffect = StunEffectClass.GetDefaultObject();
    return Super::ValidateChargeConfiguration()
        && FMath::IsFinite(MinimumOrbDiameter) && MinimumOrbDiameter > 0.0f
        && FMath::IsFinite(MaximumOrbDiameter) && MaximumOrbDiameter >= MinimumOrbDiameter
        && FMath::IsFinite(MinimumDamageMultiplier) && MinimumDamageMultiplier > 0.0f
        && FMath::IsFinite(MaximumDamageMultiplier) && MaximumDamageMultiplier >= MinimumDamageMultiplier
        && FMath::IsFinite(MinimumStunSeconds) && MinimumStunSeconds >= 0.0f
        && FMath::IsFinite(MaximumStunSeconds) && MaximumStunSeconds >= MinimumStunSeconds
        && StunEffect && StunEffect->DurationPolicy == EGameplayEffectDurationType::HasDuration
        && StunEffect->GetGrantedTags().HasTagExact(TBGameplayTags::State_Stunned);
}

bool UTBGameplayAbility_CrowBloodOrb::InitializeChargePreview(ATBProjectile* Preview, float StartServerTime) const
{
    return Preview && Preview->InitializeChargePreview(StartServerTime, FullChargeSeconds, MinimumOrbDiameter, MaximumOrbDiameter);
}

bool UTBGameplayAbility_CrowBloodOrb::InitializeReleasedChargePreview(ATBProjectile* Preview) const
{
    // 발사 동작 중에는 입력을 놓은 순간의 충전 크기 유지
    const float Diameter = FMath::Lerp(MinimumOrbDiameter, MaximumOrbDiameter, GetChargeAlpha());
    return Preview && Preview->InitializeChargePreview(0.0f, FullChargeSeconds, Diameter, Diameter);
}

bool UTBGameplayAbility_CrowBloodOrb::GetProjectileLaunchTransform_Implementation(FTransform& OutTransform) const
{
    const ATBPlayer* Player = Cast<ATBPlayer>(GetAvatarActorFromActorInfo());
    const USkeletalMeshComponent* Mesh = IsValid(Player) ? Player->GetMesh() : nullptr;
    FVector AimPoint;
    if (!IsValid(Mesh) || !Mesh->DoesSocketExist(ChargePreviewSocketName)
        || ChargePreviewLocationOffset.ContainsNaN() || !GetProjectileAimPoint(AimPoint)) return false;

    // Launch 노티파이 시점의 서버 본체 소켓을 사용하며 카메라 위치로 대체하지 않음
    const FVector SpawnLocation = Mesh->GetSocketTransform(ChargePreviewSocketName).TransformPosition(ChargePreviewLocationOffset);
    FVector Direction = AimPoint - SpawnLocation;
    if (SpawnLocation.ContainsNaN() || Direction.ContainsNaN() || !Direction.Normalize()) return false;

    OutTransform = FTransform(Direction.Rotation(), SpawnLocation);
    return OutTransform.IsValid();
}

bool UTBGameplayAbility_CrowBloodOrb::ConfigureProjectileBeforeLaunch(ATBProjectile* Projectile)
{
    if (!Super::ConfigureProjectileBeforeLaunch(Projectile) || !Projectile) return false;

    // 동일한 차징 비율로 실제 충돌 크기와 성공 명중 후 스턴 확정
    const float Alpha = GetChargeAlpha();
    return Projectile->SetFlightDiameter(FMath::Lerp(MinimumOrbDiameter, MaximumOrbDiameter, Alpha))
        && Projectile->SetStunPayload(FMath::Lerp(MinimumStunSeconds, MaximumStunSeconds, Alpha), StunEffectClass);
}

float UTBGameplayAbility_CrowBloodOrb::GetProjectileDamageAtLaunch() const
{
    // DA_Crow의 Skill2Damage를 기준으로 차징 피해 배율 적용
    return Super::GetProjectileDamageAtLaunch() * FMath::Lerp(MinimumDamageMultiplier, MaximumDamageMultiplier, GetChargeAlpha());
}
