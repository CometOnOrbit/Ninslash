#include <game/flail.h>
#include <game/server/gamecontext.h>
#include <game/weapons/weapon_script_runtime.h>

#include "boomerang.h"
#include "electrowall.h"
#include "harpoon.h"
#include "laser.h"
#include "sawblade.h"
#include "weapon.h"
#include "weapon_behavior.h"

namespace
{
constexpr int WEAPON_CHARGE_MAX = 100;
constexpr int WEAPON_CHARGE_STEP = 1;
constexpr int THROWN_WEAPON_CHARGE_STEP = 3;
} // namespace

namespace
{
vec2 RandomDirection()
{
	return normalize(vec2(frandom() - 0.5f, frandom() - 0.5f));
}

bool HasScriptEvent(CWeapon &Weapon, EWeaponScriptEvent Event, const char **ppStableId)
{
	const char *pStableId = CWeaponCatalog::StableId(Weapon.GetWeaponSpec());
	if(ppStableId)
		*ppStableId = pStableId;
	return pStableId && CWeaponScriptRuntime::HasHandler(pStableId, Event);
}

bool DispatchScriptEvent(CWeapon &Weapon, EWeaponScriptEvent Event, const char *pStableId)
{
	char aError[256];
	if(CWeaponScriptRuntime::Dispatch(pStableId, Event, &Weapon, aError, sizeof(aError)))
		return true;
	Weapon.GameServer()->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-script", aError);
	return false;
}

} // namespace

bool CWeaponBehaviorExecutor::CreateElectroWall(CWeapon &Weapon)
{
	float BestDistance = 9000.0f;
	vec2 Point1;
	vec2 Point2;
	bool Found = false;
	for(int i = 0; i < 10; ++i)
	{
		const float Angle = float(i) / 10.0f * pi + Weapon.m_Angle;
		vec2 To1 = Weapon.m_Pos + vec2(cos(Angle), sin(Angle)) * 900.0f;
		vec2 To2 = Weapon.m_Pos - vec2(cos(Angle), sin(Angle)) * 900.0f;
		if(Weapon.GameServer()->Collision()->IntersectLine(Weapon.m_Pos, To1, 0, &To1) &&
		   Weapon.GameServer()->Collision()->IntersectLine(Weapon.m_Pos, To2, 0, &To2) &&
		   distance(To1, To2) < BestDistance)
		{
			BestDistance = distance(To1, To2);
			Point1 = To1;
			Point2 = To2;
			Found = true;
		}
	}
	if(Found)
		new CElectroWall(Weapon.GameWorld(), Point1, Point2);
	return Found;
}

bool CWeaponBehaviorExecutor::Fire(CWeapon &Weapon, float *pKnockback)
{
	Weapon.m_Disabled = false;
	if(!Weapon.m_CanFire || Weapon.m_ReloadTimer > 0)
		return false;
	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_HARPOON) &&
	   CHarpoonBolt::OwnerHasActive(Weapon.GameWorld(), Weapon.m_Owner))
		return false;
	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_BOOMERANG) &&
	   CBoomerang::OwnerHasActive(Weapon.GameWorld(), Weapon.m_Owner))
		return false;
	const int FiringType = Weapon.m_WeaponProfile.m_Combat.m_FiringType;
	if(FiringType == WFT_NONE)
		return false;
	if(FiringType == WFT_ACTIVATE)
		return Weapon.Activate();
	if(Weapon.m_IsTurret)
		Weapon.m_Ammo = Weapon.m_MaxAmmo;
	if(Weapon.m_UseAmmo && Weapon.m_MaxAmmo > 0 && Weapon.m_Ammo <= 0)
	{
		if(Weapon.m_LastNoAmmoSound + Weapon.Server()->TickSpeed() <= Weapon.Server()->Tick())
		{
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_WEAPON_NOAMMO);
			Weapon.m_LastNoAmmoSound = Weapon.Server()->Tick();
		}
		return false;
	}

	Weapon.UpdateStats();
	if(Weapon.m_BurstMax > 1 && ++Weapon.m_BurstCount >= Weapon.m_BurstMax)
		Weapon.m_BurstCount = 0;
	if(Weapon.m_BurstCount > 0)
	{
		Weapon.m_ReloadTimer =
			Weapon.m_FireRate * Weapon.m_WeaponProfile.m_Combat.m_BurstReload * Weapon.Server()->TickSpeed() / 1000;
		Weapon.m_BurstReloadTimer = Weapon.m_FireRate * Weapon.Server()->TickSpeed() / 1000;
	}
	else
	{
		Weapon.m_ReloadTimer = Weapon.m_FireRate * Weapon.Server()->TickSpeed() / 1000;
		Weapon.m_BurstReloadTimer = 0;
	}
	if(Weapon.m_IsTurret)
		Weapon.m_ReloadTimer *= 1.5f;

	const char *pStableId = 0;
	const bool ScriptedFire = HasScriptEvent(Weapon, EWeaponScriptEvent::Fire, &pStableId);
	if(ScriptedFire)
	{
		if(!DispatchScriptEvent(Weapon, EWeaponScriptEvent::Fire, pStableId))
			return false;
	}
	else if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_PARRY))
	{
		if(CCharacter *pOwnerChar = Weapon.GameServer()->GetPlayerChar(Weapon.m_Owner))
			pOwnerChar->StartSpikedBatSwing(Weapon.m_Direction);
		if(Weapon.m_FireSound >= 0)
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, Weapon.m_FireSound);
	}
	else if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_SAWBLADE))
	{
		const vec2 Muzzle = Weapon.m_Pos + Weapon.m_Direction * 36.0f;
		new CSawBlade(Weapon.GameWorld(), Weapon.m_Owner, Muzzle, Weapon.m_Direction, Weapon.m_WeaponSpec);
		Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_GRENADE_FIRE);
	}
	else if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_HARPOON))
	{
		const vec2 Muzzle = Weapon.m_Pos + Weapon.m_Direction * 44.0f;
		new CHarpoonBolt(Weapon.GameWorld(), Weapon.m_Owner, Muzzle, Weapon.m_Direction, Weapon.m_WeaponSpec);
		Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_SHOTGUN_FIRE);
	}
	else if(FiringType == WFT_PROJECTILE || FiringType == WFT_MELEE)
		Weapon.CreateProjectile();
	else if(FiringType == WFT_HOLD)
	{
		const bool Flamer = WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_FLAMER);
		const bool Cryo = WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_CRYO);
		Weapon.m_TriggerTick =
			Weapon.Server()->Tick() + Weapon.m_FireRate * (Flamer ? 2 : 1) * Weapon.Server()->TickSpeed() / 1000;
		if(Cryo)
		{
			if(CCharacter *pOwnerChar = Weapon.GameServer()->GetPlayerChar(Weapon.m_Owner))
			{
				const vec2 Muzzle = Weapon.m_Pos + Weapon.m_Direction * 48.0f + vec2(0.0f, -12.0f);
				pOwnerChar->ApplyCryoCone(Muzzle, Weapon.m_Direction,
										  CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec));
			}
		}
		if(Weapon.m_WeaponProfile.m_Definition.m_aFireSound[0])
			Weapon.GameServer()->CreateWeaponSound(Weapon.m_Pos, Weapon.m_WeaponSpec, 0);
		else if(Weapon.m_FireSound >= 0)
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, Weapon.m_FireSound);
	}
	else
		return false;

	if(pKnockback)
		*pKnockback = Weapon.m_KnockBack;
	if(Weapon.m_Ammo > 0 && !Weapon.m_InfiniteAmmo)
		Weapon.m_Ammo--;
	return true;
}

bool CWeaponBehaviorExecutor::Activate(CWeapon &Weapon)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Activate, &pStableId))
		return DispatchScriptEvent(Weapon, EWeaponScriptEvent::Activate, pStableId);
	if(Weapon.m_DestructionTick)
		return false;
	const CWeaponDefinition &Definition = Weapon.m_WeaponProfile.m_Definition;
	if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_CONTROLLER_ACTIVATE))
	{
		if(Weapon.GameServer()->m_pController->TriggerWeapon(&Weapon))
		{
			Weapon.m_DestructionTick = 1;
			return true;
		}
		return false;
	}
	if(!WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_BOMB))
		return false;
	if(Weapon.GameServer()->m_pController->InBombArea(Weapon.m_Pos))
	{
		const float ReloadTicks = Weapon.m_FireRate * Weapon.Server()->TickSpeed() / 1000;
		Weapon.m_ReloadTimer = ReloadTicks * (0.5f + frandom() * 0.5f);
		Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_BOMB_BEEP);
		Weapon.m_BombResetTick = Weapon.Server()->Tick() + Weapon.Server()->TickSpeed();
		if(Weapon.m_Owner >= 0 && (Weapon.m_BombCounter == 0 || Weapon.m_BombCounter % 3 == 0))
			Weapon.GameServer()->SendBroadcastFormat(
				Weapon.m_Owner, false, "Arming bomb... %d", 4 - Weapon.m_BombCounter / 3);
		if(Weapon.m_BombCounter++ > 12 && Weapon.GameServer()->m_pController->TriggerWeapon(&Weapon))
		{
			Weapon.m_DestructionTick = Weapon.Server()->Tick() + 20.0f * Weapon.Server()->TickSpeed();
			Weapon.m_AttackTick = Weapon.Server()->Tick();
			Weapon.m_BombCounter = 0;
			Weapon.m_BombDisarmCounter = 0;
			Weapon.GameServer()->m_pController->TriggerBomb();
			return true;
		}
	}
	else
	{
		Weapon.m_ReloadTimer = Weapon.m_FireRate * Weapon.Server()->TickSpeed() / 1000 * 3.0f;
		Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_BOMB_DENIED);
		Weapon.m_BombCounter = 0;
		Weapon.m_BombResetTick = 0;
	}
	return false;
}

bool CWeaponBehaviorExecutor::Charge(CWeapon &Weapon)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Charge, &pStableId))
		return DispatchScriptEvent(Weapon, EWeaponScriptEvent::Charge, pStableId);
	if(!Weapon.m_CanFire || Weapon.m_ReloadTimer > 0)
		return false;
	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_HARPOON) &&
	   CHarpoonBolt::OwnerHasActive(Weapon.GameWorld(), Weapon.m_Owner))
		return false;
	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_BOOMERANG) &&
	   CBoomerang::OwnerHasActive(Weapon.GameWorld(), Weapon.m_Owner))
		return false;
	if(Weapon.m_UseAmmo && Weapon.m_MaxAmmo > 0 && Weapon.m_Ammo <= 0)
	{
		if(Weapon.m_LastNoAmmoSound + Weapon.Server()->TickSpeed() <= Weapon.Server()->Tick())
		{
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_WEAPON_NOAMMO);
			Weapon.m_LastNoAmmoSound = Weapon.Server()->Tick();
		}
		return false;
	}
	const CWeaponDefinition &Definition = Weapon.m_WeaponProfile.m_Definition;
	if(!Weapon.m_DestructionTick)
	{
		if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_BALL))
			Weapon.m_AttackTick = Weapon.Server()->Tick();
		else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_TIMED))
		{
			Weapon.m_AttackTick = Weapon.Server()->Tick();
			Weapon.m_DestructionTick = Weapon.Server()->Tick() + 2.0f * Weapon.Server()->TickSpeed();
		}
		else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_LASER) ||
				WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_DROP) ||
				WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_ELECTROWALL))
		{
			Weapon.m_AttackTick = Weapon.Server()->Tick();
			Weapon.m_TriggerTick = Weapon.Server()->Tick() + 2.0f * Weapon.Server()->TickSpeed();
			Weapon.m_DestructionTick = Weapon.Server()->Tick() + 4.0f * Weapon.Server()->TickSpeed();
		}
		else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_AREA_SHIELD))
		{
			Weapon.m_AttackTick = Weapon.Server()->Tick();
			Weapon.m_TriggerTick = Weapon.Server()->Tick() + 2.0f * Weapon.Server()->TickSpeed();
			Weapon.m_DestructionTick = Weapon.Server()->Tick() + 10.0f * Weapon.Server()->TickSpeed();
		}
	}
	const int ChargeStep =
		Weapon.m_WeaponProfile.m_Combat.m_FiringType == WFT_THROW ? THROWN_WEAPON_CHARGE_STEP : WEAPON_CHARGE_STEP;
	Weapon.m_Charge = min(Weapon.m_Charge + ChargeStep, WEAPON_CHARGE_MAX);
	return true;
}

bool CWeaponBehaviorExecutor::ReleaseCharge(CWeapon &Weapon, float *pKnockback)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Release, &pStableId))
		return DispatchScriptEvent(Weapon, EWeaponScriptEvent::Release, pStableId);
	(void)pKnockback;
	if(!Weapon.m_CanFire)
	{
		Weapon.m_Charge = 0;
		return false;
	}
	if(Weapon.m_Charge <= 0)
	{
		Weapon.m_Charge = 0;
		return false;
	}
	if(Weapon.m_WeaponProfile.m_Combat.m_FiringType == WFT_CHARGE)
	{
		const CWeaponDefinition &Definition = Weapon.m_WeaponProfile.m_Definition;
		if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_CHARGED_BURST))
		{
			Weapon.m_TriggerCount = Weapon.m_WeaponSpec.m_Level;
			if(Weapon.m_TriggerCount)
				Weapon.m_TriggerTick =
					Weapon.Server()->Tick() + Weapon.m_FireRate * 0.5f * Weapon.Server()->TickSpeed() / 1000;
		}
		if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_FLAIL))
		{
			Weapon.m_StrikeCharge = Weapon.m_Charge;
			Weapon.m_TriggerTick = Weapon.Server()->Tick() + FLAIL_STRIKE_TICKS;
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_TOOL_FIRE);
		}
		else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_BOOMERANG))
		{
			const float Power = mix(Weapon.m_WeaponProfile.m_Combat.m_ChargePowerMin,
									Weapon.m_WeaponProfile.m_Combat.m_ChargePowerMax,
									clamp(Weapon.m_Charge, 0, 100) / 100.0f);
			new CBoomerang(Weapon.GameWorld(), Weapon.m_Owner, Weapon.m_Pos, Weapon.m_Direction, Power, Weapon.m_WeaponSpec);
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, SOUND_TOOL_FIRE);
		}
		else
			Weapon.CreateProjectile();
		if(Weapon.m_UseAmmo && Weapon.m_Ammo > 0 && !Weapon.m_InfiniteAmmo)
			--Weapon.m_Ammo;
		Weapon.m_Charge = 0;
	}
	Weapon.m_ReloadTimer = Weapon.m_FireRate * Weapon.Server()->TickSpeed() / 1000;
	Weapon.m_SkipPickTick = Weapon.Server()->Tick() + Weapon.Server()->TickSpeed() * 0.1f;
	return true;
}

bool CWeaponBehaviorExecutor::Throw(CWeapon &Weapon)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Throw, &pStableId))
		return DispatchScriptEvent(Weapon, EWeaponScriptEvent::Throw, pStableId);
	if(Weapon.m_Released)
		return false;

	vec2 Velocity;
	Velocity.x = sin(Weapon.m_Direction.x) * (Weapon.m_Direction.x > 0.0f ? 1 : -1) * Weapon.m_Vel.x;
	Velocity.y = sin(Weapon.m_Direction.y) * (Weapon.m_Direction.y > 0.0f ? 1 : -1) * Weapon.m_Vel.y;
	Weapon.m_Vel =
		Velocity + Weapon.m_Direction * Weapon.m_Charge * 0.24f * Weapon.m_WeaponProfile.m_Combat.m_ThrowForce;
	Weapon.m_Angle = 0.0f;
	Weapon.m_AngleForce = Weapon.m_Vel.x * 0.3f;

	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_SHURIKEN))
	{
		Weapon.m_AngleForce = Weapon.m_Charge * 0.1f * (Weapon.m_Direction.x < 0 ? -1.0f : 1.0f);
		Weapon.m_AttackTick = Weapon.Server()->Tick();
	}

	Weapon.m_Charge = 0;
	Weapon.m_Released = true;
	if(WeaponHasBehavior(Weapon.m_WeaponProfile.m_Definition, WEAPON_BEHAVIOR_VISION_GRENADE))
	{
		// A vision grenade detonates on its first solid collision or after a
		// bounded fuse. It has no damage/explosion profile of its own.
		Weapon.m_DestructionTick = Weapon.Server()->Tick() + 3 * Weapon.Server()->TickSpeed();
		Weapon.m_AttackTick = Weapon.Server()->Tick();
	}
	return true;
}

void CWeaponBehaviorExecutor::CreateProjectile(CWeapon &Weapon)
{
	const vec2 Offset = Weapon.m_WeaponProfile.m_Visual.m_ProjectileOffset;
	vec2 StartPos = Weapon.m_Pos + Weapon.m_Direction * Offset.x + vec2(0, Offset.y);
	const int FiringType = Weapon.m_WeaponProfile.m_Combat.m_FiringType;
	if(FiringType == WFT_PROJECTILE || FiringType == WFT_HOLD)
		Weapon.GameServer()->Collision()->IntersectLine(Weapon.m_Pos, StartPos, 0, &StartPos);

	Weapon.GameServer()->CreateProjectile(CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec),
										  Weapon.m_Charge,
										  StartPos,
										  Weapon.m_Direction,
										  Weapon.m_Pos + vec2(0, 20));
	if(FiringType != WFT_HOLD && Weapon.m_WeaponProfile.m_Definition.m_aFireSound[0])
	{
		Weapon.GameServer()->CreateWeaponSound(Weapon.m_Pos, Weapon.m_WeaponSpec, 0);
		if(Weapon.m_WeaponProfile.m_Definition.m_aFireSound2[0])
			Weapon.GameServer()->CreateWeaponSound(Weapon.m_Pos, Weapon.m_WeaponSpec, 1);
	}
	else if(Weapon.m_FireSound >= 0 && FiringType != WFT_HOLD)
	{
		Weapon.GameServer()->CreateSound(Weapon.m_Pos, Weapon.m_FireSound);
		if(Weapon.m_FireSound2 >= 0)
			Weapon.GameServer()->CreateSound(Weapon.m_Pos, Weapon.m_FireSound2);
	}
}

void CWeaponBehaviorExecutor::Trigger(CWeapon &Weapon)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Trigger, &pStableId))
	{
		DispatchScriptEvent(Weapon, EWeaponScriptEvent::Trigger, pStableId);
		return;
	}
	if(Weapon.m_WeaponProfile.m_Combat.m_FiringType == WFT_HOLD)
	{
		if(Weapon.m_WeaponProfile.m_Visual.m_RenderType != WRT_SPIN || Weapon.Server()->Tick() % 2 == 0)
			CreateProjectile(Weapon);
		return;
	}

	const CWeaponDefinition &Definition = Weapon.m_WeaponProfile.m_Definition;
	if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_FLAIL))
	{
		Weapon.m_TriggerTick = 0;
		if(Weapon.m_Released || Weapon.m_Owner < 0)
			return;
		vec2 Tip = Weapon.m_Pos + Weapon.m_Direction * FlailReach(Weapon.m_StrikeCharge);
		const bool Wall = Weapon.GameServer()->Collision()->IntersectLine(Weapon.m_Pos, Tip, 0, &Tip);
		Weapon.GameServer()->CreateProjectile(CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec),
											  Weapon.m_StrikeCharge,
											  Tip,
											  Weapon.m_Direction,
											  Weapon.m_Pos);
		Weapon.GameServer()->CreateSound(Tip, Wall ? SOUND_METAL_HIT : SOUND_TOOL_HIT);
		return;
	}
	if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_LASER))
	{
		Weapon.m_TriggerTick = Weapon.Server()->Tick() + 0.05f * Weapon.Server()->TickSpeed();
		new CLaser(&Weapon.GameServer()->m_World,
				   Weapon.m_Pos,
				   RandomDirection(),
				   160.0f,
				   CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec),
				   4,
				   -2);
		new CLaser(&Weapon.GameServer()->m_World,
				   Weapon.m_Pos,
				   RandomDirection(),
				   160.0f,
				   CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec),
				   4,
				   -2);
	}
	else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_DROP))
	{
		Weapon.m_TriggerTick = Weapon.Server()->Tick() + 0.25f * Weapon.Server()->TickSpeed();
		Weapon.GameServer()->CreateEffect(FX_SMALLELECTRIC, Weapon.m_Pos);
		int PickupType = POWERUP_KIT;
		if(frandom() < 0.35f)
			PickupType = POWERUP_HEALTH;
		else if(frandom() < 0.4f)
			PickupType = POWERUP_AMMO;
		else if(frandom() < 0.6f)
			PickupType = POWERUP_ARMOR;
		Weapon.GameServer()->m_pController->DropPickup(
			Weapon.m_Pos + vec2(0, -6),
			PickupType,
			vec2(frandom() - frandom(), frandom() - frandom() * 1.4f) * 14.0f,
			0);
	}
	else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_ELECTROWALL))
	{
		Weapon.m_TriggerTick = Weapon.Server()->Tick() + 0.1f * Weapon.Server()->TickSpeed();
		if(CreateElectroWall(Weapon))
		{
			Weapon.GameServer()->CreateEffect(FX_SMALLELECTRIC, Weapon.m_Pos);
			Weapon.m_DestructionTick = Weapon.Server()->Tick();
		}
	}
}

void CWeaponBehaviorExecutor::SelfDestruct(CWeapon &Weapon)
{
	const char *pStableId = 0;
	if(HasScriptEvent(Weapon, EWeaponScriptEvent::Destroy, &pStableId))
		DispatchScriptEvent(Weapon, EWeaponScriptEvent::Destroy, pStableId);
	if(!Weapon.m_Released)
		Weapon.GameServer()->m_pController->ReleaseWeapon(&Weapon);
	const CWeaponDefinition &Definition = Weapon.m_WeaponProfile.m_Definition;
	if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_TIMED) ||
	   WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_LASER) ||
	   WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_GRENADE_DROP) ||
	   WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_BOMB))
	{
		Weapon.GameServer()->CreateExplosion(Weapon.m_Pos,
											 CAttackSource::PlayerWeapon(Weapon.m_Owner, Weapon.m_WeaponSpec));
	}
	else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_ELECTROWALL))
		Weapon.GameServer()->CreateEffect(FX_SMALLELECTRIC, Weapon.m_Pos);
	else if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_VISION_GRENADE))
	{
		const int Kind = Definition.m_VisionKind == WEAPON_VISION_BLIND ? 1 : 0;
		const float Radius = Kind == 0 ? 768.0f : 640.0f;
		Weapon.GameServer()->CreateVisionBurst(Weapon.m_Pos, Kind, Radius);
	}
	Weapon.GameServer()->m_World.DestroyEntity(&Weapon);
}
