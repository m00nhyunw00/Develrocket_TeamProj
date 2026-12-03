#pragma once

#include "NativeGameplayTags.h"

namespace TBGameplayTags
{
	// 캐릭터 상태 ----------------------

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stunned);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_MovementBlocked);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable_Timed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Bleeding);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Combat);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Draining);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Aiming);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Reloading);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Jumping);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Rolling);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stealthed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Sprinting);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Empowered);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Lobby);
	
	// 쿨다운 ----------------------
	
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_PrimaryAttack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_SecondaryAction);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Melee);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Mobility);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Skill1);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Skill2);
	
	
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_MonsterSkill);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_DemonRangedBurst);

	// 전투 Ability ----------------------

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_PrimaryAttack);
	// 기본 공격과 분리한 연사 입력 유지
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_AutoFire);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_SecondaryAction);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Aim);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Skill1);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Skill2);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Melee);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Reload);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Mobility);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Death);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_MonsterLeap);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_MonsterBoom);
	
	// 상호작용 Ability ----------------------
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Interaction);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Interaction_Drain);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Interaction_Instant);
	
	// 데이터 타입 (SetByCaller용) ----------------------
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Reload_BloodCost);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Reload_LoadedGain);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Heal);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_MoveSpeedBonus);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Duration);
	
	// 공격·피격·강화 연출 ----------------------
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_Spawn);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_Invulnerable);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_Stealth);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_BloodPulse);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_SunBurn);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Player_DamageTaken);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Monster_Boom);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Attack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Attack_Weapon_BloodTrail);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Blood_World);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Blood_Flesh_Red);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Blood_Flesh_Green);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Slash_World);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Slash_Flesh_Red);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Impact_Slash_Flesh_Green);
	
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Blackwood_Attack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Blackwood_Attack_Fire);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Blackwood_Attack_Melee);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Blackwood_Attack_Sprint);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Blackwood_Empowered);
	
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Amanai_Attack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Amanai_Attack_HeavyAttack);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Amanai_Attack_Guard);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Amanai_Attack_Dash);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(GameplayCue_Amanai_Attack_SwordWave);
	
	// 이벤트 발생 시점 전달 ----------------------
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Projectile_Launch);
}
