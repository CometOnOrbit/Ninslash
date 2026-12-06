#ifndef GAME_SERVER_ENTITIES_CHARACTER_H
#define GAME_SERVER_ENTITIES_CHARACTER_H

#include <game/server/entity.h>
#include <game/weapons/weapon_catalog.h>
#include <game/special_weapons.h>
#include <generated/game_data.h>
#include <generated/protocol.h>

#include <game/gamecore.h>

#include <game/weapons/weapons.h>
#include <game/server/aiskin.h>

enum
{
	WEAPON_GAME = -3,  // team switching etc
	WEAPON_SELF = -2,  // console kill command
	WEAPON_WORLD = -1, // death tiles etc
};

enum BaseDamage
{
	RED_BASE = -3,
	BLUE_BASE = -2,
	NEUTRAL_BASE = -1,
};

class CCharacter : public CEntity
{
	MACRO_ALLOC_POOL_ID()

  public:
	// character's size
	static const int ms_PhysSize = 28;

	CCharacter(CGameWorld *pWorld);
	virtual ~CCharacter();

	virtual void Reset();
	virtual void Destroy();
	virtual void Tick();
	virtual void TickDefered();
	virtual void TickPaused();
	virtual void Snap(int SnappingClient);

	void SetDroidPawn(bool On);

	bool IsGrounded();
	bool IsZombie() { return m_Zombie; }

	int m_GrenadeGiveCooldown;

	bool PlayerCollision() { return m_Core.m_PlayerCollision; }

	bool Wallrun() { return (abs(m_Core.m_Wallrun) > 0 && abs(m_Core.m_Wallrun) < 10); }

	void HandleWeaponSwitch();
	void DoWeaponSwitch();

	void HandleWeapons();

	bool m_ExplodeOnDeath;

	void Warp();
	void Deathray(bool Kill = true);
	void Electrocute(float Duration);
	void Slow(float Duration);
	void AddRecoil(vec2 Force) { m_Recoil += Force; }
	void Jumppad();

	void OnPredictedInput(CNetObj_PlayerInput *pNewInput);
	void OnDirectInput(CNetObj_PlayerInput *pNewInput);
	void ResetInput();
	void FireWeapon();

	void ReleaseWeapons();

	void Die(const CAttackSource &Source, bool SkipKillMessage = false, bool IsTurret1 = false);
	bool TakeDamage(const CAttackSource &Source, int Dmg, vec2 Force, vec2 Pos) override;
	void SetAflame(float Duration, const CAttackSource &Source);
	void TakeDeathtileDamage();
	void TakeSawbladeDamage(vec2 SawbladePos);
	void TakeDeathrayDamage();

	vec2 m_SpawnPos;

	bool Spawn(class CPlayer *pPlayer, vec2 Pos);
	bool SpawnNpc(int Slot, int Team, vec2 Pos);
	bool Remove();

	void Teleport(vec2 Pos);

	bool GiveBomb();
	bool IsBombCarrier();

	bool IncreaseHealth(int Amount);
	bool IncreaseAmmo(int Amount);
	bool IncreaseArmor(int Amount);

	bool AddKit();
	bool AddKits(int Amount);

	void SetArmor(int Armor);
	void SetHealth(int Health);
	void RefillHealth();

	void SetEmote(int Emote, int Tick);
	void SetEmoteFor(int Emote, int Ticks, int LockEmote = 0, bool UseTime = true);

	bool IsAlive() const { return m_Alive; }
	class CPlayer *GetPlayer() { return m_pPlayer; }
	CCharacter *GetCharacter() { return m_Alive ? this : 0; }
	int GetCID() const;
	int GetTeam();
	int CoreIndex() const;
	int NpcSlot() const { return m_NpcSlot; }
	bool IsNpc() const { return m_pPlayer == 0 && m_IsBot; }

	CAISkin m_AISkin;
	class CAI *m_pAI;
	bool m_ToBeKicked;
	void SetAISkin();
	void SetCustomSkin(int Type);
	void SetRandomSkin();
	void MarkToBeKicked();
	bool ToBeKicked() const;

	struct
	{
		char m_TopperName[64];
		char m_EyeName[64];
		char m_HeadName[64];
		char m_BodyName[64];
		char m_HandName[64];
		char m_FootName[64];
		int m_ColorBody;
		int m_ColorFeet;
		int m_ColorTopper;
		int m_ColorSkin;
		bool m_IsBot;
		int m_BloodColor;
	} m_TeeInfos;

	class CWeapon *GetWeapon(int Slot = -1)
	{
		if(Slot >= NUM_SLOTS)
			return 0;

		if(Slot < 0 && m_WeaponSlot >= 0 && m_WeaponSlot < NUM_SLOTS)
			return m_apWeapon[m_WeaponSlot];

		if(Slot < 0)
			return 0;

		return m_apWeapon[Slot];
	}
	int CurrentWeaponFiringType() const;

	bool m_ForceCoreSend;

	bool m_IsBot;
	int m_HiddenHealth;
	int m_MaxHealth;

	bool m_Silent;

	bool m_WeaponPicked;

	void SaveData();

	int m_SkipPickups;

	int m_DeathTileTimer;

	int m_BombStatus;

	bool UpgradeWeapon();

	int m_WeaponSlot;
	int m_WantedSlot;

	int GetMask();

	bool AddClip();

	// for pickup drops, easy access
	bool HasAmmo();

	bool GiveWeapon(CWeapon *pWeapon);
	int GetWeaponSlot() { return clamp(m_WeaponSlot, 0, 3); }
	int GetWeaponPowerLevel(int WeaponSlot = -1);
	int FreeSlot();

	bool PickWeapon(class CWeapon *pWeapon);

	void RandomizeInventory();

	void AutoWeaponChange();

	void GiveStartWeapon();

	int m_PickedWeaponSlot;

	int m_Type;

	enum Types
	{
		PLAYER,
		ROBOT
	};

	bool SetLandmine();
	bool SetElectromine();

	void DropWeapon();

	int m_CryTimer;
	int m_CryState;

	void Cry();

	bool m_DelayedKill;

	CCharacterCore GetCore() { return m_Core; }
	vec2 GetPosition() { return m_Pos; }

	vec2 GetVel() { return m_Core.m_Vel; }

	vec2 m_LatestHitVel;

	int m_QueuedCustomWeapon;

	int m_aItem[NUM_PLAYERITEMS];

	bool IgnoreCollision()
	{
		if(m_IgnoreCollision || m_aStatus[STATUS_SPAWNING] > 0.0f)
			return true;

		return false;
	}

	bool Invisible();

	bool IsSliding()
	{
		if(m_Core.m_Slide != 0)
			return true;

		return false;
	}

	int m_ShieldHealth;
	int m_ShieldRadius;

	void SelectItem(int Item);
	void UseKit(int Kit, vec2 Pos);
	bool GiveBuff(int Item);
	void GiveRandomBuff();

	int m_AttackTick;
	int m_DamageTakenTick;
	int m_SendInventoryTick;

	int m_Kits;

	int Reflect();
	bool m_DamagedByPlayer;

	int GetArmor() const { return m_Armor; }
	int GetHealth() const { return m_Health; }

	// inventory
	void InventoryRoll(int Slot);
	void DropItem(int Slot, vec2 Pos);
	void SwapItem(int Item1, int Item2);
	void CombineItem(int Item1, int Item2, int Operation);
	void SendInventory();

	void ReleaseWeapon(class CWeapon *pWeapon = 0);
	bool TriggerWeapon(class CWeapon *pWeapon = 0);

	bool UpgradeTurret(vec2 Pos, vec2 Dir, int Slot = -1);
	bool Deathrayed() const { return m_ElectroWallCooldown > 0; }
	void ApplyDazed(int Ticks);
	void StartSpikedBatSwing(vec2 Dir);
	void ApplyCryoCone(vec2 Origin, vec2 Dir, const CAttackSource &Src);
	void ApplyFrostHit(const CAttackSource &Src);
	bool IsHoldingFire() const { return (m_LatestInput.m_Fire & 1) != 0; }
	void SetHarpoonVel(vec2 Vel) { m_Core.m_Vel = Vel; }
	void MoveHarpoonTarget(vec2 NewPos)
	{
		m_Core.m_Pos = NewPos;
		m_Pos = NewPos;
		m_Core.m_Vel = vec2(0.0f, 0.0f);
	}

  private:
	void InitBody(vec2 Pos);
	void TickNpcAI();
	void TickSpikedBat();
	void FillCharacterSnap(CNetObj_Character *pCharacter, int SnappingClient);

	// player controlling this character; 0 for humanoid NPCs
	class CPlayer *m_pPlayer;
	int m_NpcSlot;
	int m_Team;

	class CWeapon *m_apWeapon[12];

	bool m_IgnoreCollision;

	int m_DeathrayTick;
	int m_DamageSoundTimer;

	int m_LastStatusEffect;

	int m_PrevWeapon;
	int m_ElectroWallCooldown;

	int m_MaskEffectTick;

	int m_aStatus[NUM_STATUSS];
	int m_BatSwingTick;
	vec2 m_BatSwingDir;
	uint64_t m_BatHitMask;
	bool m_BatParriedThisSwing;
	bool m_BatHitDroid;
	SFrostState m_FrostState;
	bool m_FrostHitThisTick;
	int m_CryoDmgTick;
	CAttackSource m_aStatusSource[NUM_STATUSS];
	void UpdateCoreStatus();

	bool m_Zombie;
	bool m_Spawned;
	bool m_Alive;

	int m_AcidTimer;

	vec2 m_Recoil;

	int m_ChangeDirTick;
	int m_LastDir;

	int m_ChargeTick;
	int m_FireBufferEndTick;
	int m_SwitchBufferEndTick;

	int m_Flamethrower;
	void Flamethrower();

	CCharacter *m_LockedTo;

	int m_PainSoundTimer;

	int m_ReloadTimer;

	int m_DamageTaken;

	int m_EmoteType;
	int m_EmoteStop;
	int m_EmoteLockStop;

	// last tick that the player took any action ie some input
	int m_LastAction;
	int m_LastBlink;
	int m_LastNoAmmoSound;

	int m_LastReloadingSound;

	// these are non-heldback inputs
	CNetObj_PlayerInput m_LatestPrevInput;
	CNetObj_PlayerInput m_LatestInput;

	// input
	CNetObj_PlayerInput m_PrevInput;
	CNetObj_PlayerInput m_Input;
	int m_NumInputs;
	int m_Jumped;

	int m_Health;
	int m_Armor;

	// the player core for the physics
	CCharacterCore m_Core;

	// info for dead reckoning
	int m_ReckoningTick;			// tick that we are performing dead reckoning From
	CCharacterCore m_SendCore;		// core that we should send
	CCharacterCore m_ReckoningCore; // the dead reckoning core
};

#endif
