#ifndef GAME_SERVER_PVE_DIRECTOR_H
#define GAME_SERVER_PVE_DIRECTOR_H

#include <base/vmath.h>
#include <game/pve/pve_roguelite.h>
#include <game/pve/pve_environment.h>
#include <game/weapons/weapon_catalog.h>

class CGameContext;
class CCharacter;
class CDroid;
class CEntity;
class CPveDrone;

class CPveDirector
{
	struct CPlayerRun
	{
		bool m_Connected;
		bool m_ProgressSynced;
		bool m_ChoicePending;
		bool m_LastStandUsed;
		int m_ResearchPoints;
		CPveResearchMask m_ResearchMask;
		int m_HighestInvasion;
		int m_PreferredCheckpoint;
		int m_Choices;
		int m_ChoiceNonce;
		int m_LastChoiceNonce;
		int m_LastChosenCard; // ephemeral offer history, not a save/protocol field
		int m_aOffered[3];
		int m_aStacks[NUM_PVE_CARDS];
		int m_ContractVote;
		int m_LastContractNonce;
		int m_LastResearchNonce;
		int m_LegendaryCard;
		int m_aWeaponResources[4];
		int m_Barrier;
		int m_StageKills;
		int m_SecondWindTriggers;
		int m_SalvageKits;
		int m_DirectHits;
		int m_EmpoweredBlasts;
		int m_FullVoltageReleases;
		int m_LastEmpoweredSpecialization;
		int m_PerfectSequenceShots;
		bool m_PerfectSequencePending;
		int m_TacticalReloadShots;
		int m_DeathlessFloors;
		int m_AvatarEndTick;
		int m_LastDamageTick;
		int m_LastBarrierRefitTick;
		bool m_AegisLoopUsed;
		bool m_ObjectiveCacheUsed;
		bool m_CleanExitUsed;
		bool m_DiedThisStage;
		CPveDrone *m_pDrone;
		CEntity *m_pDroneTarget;
		int m_DroneModule;
		int m_DroneSwitchReadyTick;
		int m_DroneActionTick;
		int m_LastDroneNonce;
		int m_LastBuildStateTick;
		int m_aLastBuildState[11];
		int m_KillChainStacks;
		int m_KillChainEndTick;
		int m_SustainedHits;
		int m_SustainedEndTick;
		int m_CapacitorHits;
		int m_ReaperKills;
		int m_ReaperChainEndTick;
		int m_ReaperEndTick;
		int m_ShockwaveEndTick;
		int m_InvasionFloorsCompleted;
		bool m_StageSuppliesApplied;
		bool m_EmergencyPlatingUsed;
		int m_BloodTemperTick;
		int m_BloodTemperHealed;
		int m_PendingArmor;
		int m_PendingKits;
		bool m_PendingAmmo;

		void Reset();
	};

	struct CTargetStatus
	{
		CEntity *m_pTarget;
		int m_aMarkingHits[MAX_CLIENTS];
		int m_VulnerablePercent;
		int m_VulnerableEndTick;
		int m_BleedStacks;
		int m_BleedEndTick;
		int m_BleedNextTick;
		CAttackSource m_BleedSource;
		int m_ConductiveEndTick;
	};

	struct CPendingBlast
	{
		vec2 m_Pos;
		CAttackSource m_Source;
		int m_Damage;
		int m_Tick;
	};

	CGameContext *m_pGameServer;
	bool m_TutorialSandbox;
	CPlayerRun m_aPlayers[MAX_CLIENTS];
	int m_Mode;
	int m_IntermissionState;
	int m_EndTick;
	int m_LastIntermissionSyncTick;
	int m_PerkTargetChoices;
	int m_NextNonce;
	bool m_WasWorldPaused;
	bool m_PerkAfterContract;
	int m_aContractOptions[2];
	int m_ContractNonce;
	int m_UsedContracts;
	int m_ActiveContract;
	int m_ContractState;
	int m_ContractStartTick;
	int m_ContractEndTick;
	int m_ContractProgress;
	int m_ContractTarget;
	unsigned long long m_ContractParticipants;
	CDroid *m_pEliteContractBoss;
	CDroid *m_apEliteContractGuards[8];
	int m_NumEliteContractGuards;
	class CServerRadar *m_pBlackBoxRadar;
	vec2 m_BlackBoxPos;
	int m_BlackBoxHoldTicks;
	bool m_ApplyingSecondaryEffect;
	CTargetStatus m_aTargetStatus[256];
	int m_TargetStatusCount;
	int m_TargetSummaryTick;
	int m_VulnerableTargetCount;
	int m_BleedingTargetCount;
	int m_DeathlessHordeWaves;
	bool m_AnyStageDeath;
	CPendingBlast m_aPendingBlasts[32];
	int m_PendingBlastCount;
	int m_EnvironmentBiome;
	int m_EnvironmentPhase;
	int m_EnvironmentBossPhase;
	int m_EnvironmentPhaseEndTick;
	int m_EnvironmentLevel;

	bool IsEligiblePlayer(int ClientID) const;
	int EligiblePlayerCount() const;
	int CurrentWeaponSpecialization(int ClientID) const;
	int WeaponSpecialization(const CWeaponSpec &Weapon) const;
	bool CardEligible(int ClientID, int CardID) const;
	int DrawCard(int ClientID, const bool *pExcluded, int RequiredSpecialization, bool CommonOnly) const;
	void GenerateChoices(int ClientID);
	void BeginContractVote(bool PerkAfterContract);
	void BeginPerkChoice();
	void FinishContractVote();
	void FinishIntermission();
	void ApplyChoice(int ClientID, int CardID, bool Catchup = false);
	void SendChoice(int ClientID);
	void SendContractVote(int ClientID = -1);
	void SendContractStatus(int ClientID = -1);
	void SendProgress(int ClientID);
	void UpdateEnvironment();
	void SendValidation(int ClientID, int Code);
	bool AllChoicesComplete() const;
	bool AllContractVotesComplete() const;
	void GrantCatchup(int ClientID);
	void TickBlackBox();
	void ApplyStageSupplies(int ClientID);
	void ApplyArcConductor(const CAttackSource &Source, class CEntity *pOriginalTarget, vec2 Origin, int Damage);
	CTargetStatus *TargetStatus(CEntity *pTarget, bool Create);
	void ApplyVulnerable(CEntity *pTarget, int Percent, int Seconds);
	void ApplyBleed(CEntity *pTarget, int Stacks, const CAttackSource &Source);
	int VulnerablePercent(CEntity *pTarget);
	void ProcessHit(int ClientID, CEntity *pTarget, int Damage, bool Direct);
	void TickTargetStatuses();
	void UpdateTargetSummary();
	void ScheduleSecondaryBlast(const CAttackSource &Source, vec2 Pos, int Damage);
	void TickPendingBlasts();
	void ApplyThunderhead(const CAttackSource &Source, CEntity *pTarget, int Damage);
	void TickPlayerState(int ClientID);
	void TickDrone(int ClientID);
	float DroneEfficiency(int ClientID) const;
	bool InHordeDefenseArea(int ClientID) const;
	void SendBuildState(int ClientID, bool Force = false);
	void DestroyDrone(int ClientID);
	void GrantTutorialBuildLoadout(int ClientID);

  public:
	explicit CPveDirector(CGameContext *pGameServer);
	~CPveDirector();

	bool Enabled() const;
	bool TutorialSandbox() const { return m_TutorialSandbox; }
	bool InIntermission() const { return m_IntermissionState != PVE_INTERMISSION_NONE; }
	bool TogglePauseAfterIntermission();
	int Mode() const { return m_Mode; }
	int ActiveContract() const
	{
		return Enabled() && m_ContractState == PVE_CONTRACT_STATE_ACTIVE ? m_ActiveContract : -1;
	}
	int ContractState() const { return m_ContractState; }

	void Tick();
	void OnClientEnter(int ClientID);
	void OnClientDrop(int ClientID);
	void OnProgress(int ClientID,
					int Version,
					int Points,
					int Mask0,
					int Mask1,
					int Mask2,
					int Mask3,
					int HighestInvasion,
					int PreferredCheckpoint);
	void OnResearchBuy(int ClientID, int Nonce, int CardID);
	void OnChoice(int ClientID, int Nonce, int CardID);
	void OnContractVote(int ClientID, int Nonce, int ContractID);
	void OnDroneModule(int ClientID, int Nonce, int Module);

	void StartIntermission(bool ContractVote, bool PerkChoice);
	void OnStageStart();
	void OnPlayerSpawn(int ClientID);
	void OnStageComplete(bool Success = true);
	void OnPlayerDeath(int ClientID);
	void TryEmergencyPlating(int ClientID);
	void OnBossKilled(bool ContractBoss = false);
	void OnEnemyKilled(const CAttackSource &Source, vec2 Pos, CEntity *pTarget = 0);
	void OnDroidKilled(CDroid *pDroid, const CAttackSource &Source);
	void ClearTargetStatus(CEntity *pTarget);
	void OnEntityRemoved(CEntity *pEntity);
	void OnDroneDestroyed(class CPveDrone *pDrone);
	void OnMeleeAttack(const CAttackSource &Source, vec2 Pos, int Damage);
	void OnObjectiveComplete();
	void GrantDeepSovereignBarrier();
	void OnGoldSpent(int ClientID, int Amount);
	void OnFullReload(int ClientID);
	void OnEvacuationStarted();
	void OnEvacuationZoneEntered(int ClientID);
	void OnCargoDelivered();
	void RegisterEliteContractBoss(CDroid *pBoss);
	void CompleteContract(bool Success);
	void RewardResearch(int Amount, int Reason, int HighestInvasion = 0);
	void Snap(int SnappingClient);

	int ModifyDamage(const CAttackSource &Source, int To, int Damage, class CCharacter *pVictim = 0);
	int ModifyDroidDamage(const CAttackSource &Source, int Damage, bool Boss, CDroid *pTarget);
	int ModifyGold(int ClientID, int Amount) const;
	int ModifyShopCost(int ClientID, int Cost) const;
	int ModifyBuildingCost(int ClientID, int Cost) const;
	int ModifyBuildingRepair(int ClientID, int Amount) const;
	int ModifyRecovery(int ClientID, int Amount, bool Health) const;
	int AddBarrier(int ClientID, int Amount);
	void RefundBuilding(int ClientID, int KitCost) const;
	float ModifyExplosionRadius(int Owner, float Radius) const;
	float CooldownReduction(int ClientID, const CWeaponSpec &Weapon) const;
	float MovementMultiplier(int ClientID) const;
	float InteractionSpeedBonus(int ClientID) const;
	float EnemyCountMultiplier() const;
	float DeadlineMultiplier() const;
	float ReinforcementMultiplier() const;
	float EnemySpeedMultiplier() const;
	float EnemyHealthMultiplier() const;
	bool RespawnAllowed() const;
	bool ShopsAllowed() const;
	bool UseLastStand(int ClientID);
	int PerkStacks(int ClientID, int CardID) const;
	int DroneModule(int ClientID) const;
	int DroneSwitchReadyTick(int ClientID) const;
	bool DamageDrone(int ClientID, int Damage);
	void ApplyDroneEmp(int ClientID, int Seconds = 5);
	int TeamCheckpoint() const;
	bool ProgressReady() const;
	void ClearRun();
	void ImportUsedContracts(int Mask) { m_UsedContracts |= Mask; }
	int UsedContracts() const { return m_UsedContracts; }

	int EnvironmentBiome() const { return m_EnvironmentBiome; }
	int EnvironmentPhase() const { return m_EnvironmentPhase; }
	int EnvironmentBossPhase() const { return m_EnvironmentBossPhase; }
	int EnvironmentPhaseEndTick() const { return m_EnvironmentPhaseEndTick; }
	int EnvironmentLevel() const { return m_EnvironmentLevel; }
	int EnvironmentBrightness() const;
};

#endif
