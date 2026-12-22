#pragma once

// Engine-independent game rules. This file can also be compiled by the portable
// regression tests without loading Unreal, textures, sound, or a graphics driver.
#include <cstdint>
#include <string>
#include <vector>

namespace Malediction
{
enum class ClassId { Vampire, Werewolf, Necromancer };
enum class EnemyKind { Guard, Prisoner, Infected, Undead, Acolyte, Boss };
enum class ActionId
{
    Attack, Bite, BloodProjectile, LifeSiphon,
    Scratch, SavageBite, RendingCleave,
    SoulBolt, StaffStrike, GraveDrain, SoulShackle, NightsVerdict,
    Defend, HealingDraught, ResourceTonic, Flee, RangedAttack
};
enum class BattleStatus { Inactive, Fighting, Victory, Defeat, Escaped };
enum class AttackIntent { Normal, CriticalAttempt };
enum class AnimationId
{
    DaggerSlash, VampireBite, BloodProjectile, LifeSiphon,
    AxeChop, WolfScratch, SavageBite, RendingCleave,
    SoulBolt, StaffStrike, GraveDrain, SoulShackle, NightsVerdict,
    Defend, Drink, Flee, GuardBaton, PrisonerShiv, InfectedLunge,
    UndeadClaw, AcolyteHex, BossFist, BossSlam, BossWindup, BossEnrage,
    Hurt, Heal, Resource, Bleed, Stunned, Death, Victory, LevelUp,
    UnarmedStrike, GuardStone, BossStone, Dodge, Miss
};

struct AttackCheck
{
    bool Rolled = false;
    AttackIntent Intent = AttackIntent::Normal;
    int Roll = 0, DC = 0;
    bool Hit = false, Critical = false;
};
// Fixed, visible checks: normal DC 7; deliberately risky critical attempt DC 14.
// A natural 1 misses and a natural 20 critically hits under either intent.
AttackCheck EvaluateAttackCheck(int roll, AttackIntent intent);

struct ProjectileReaction
{
    std::uint64_t Token = 0;          // Zero means no unresolved projectile.
    int Actor = -1, EventIndex = -1, RawDamage = 0;
    AnimationId Animation = AnimationId::GuardStone;
    // The presentation normalizes RELEASE -> IMPACT to [0,1], independently
    // of animation duration/reduced motion. Record the FIRST press only.
    float WindowOpen = .70f, WindowClose = .94f;
};

struct Fighter
{
    std::string Name;
    EnemyKind Kind = EnemyKind::Guard; // Ignored for the player.
    int Id = -1;
    int Health = 0;
    int MaxHealth = 0;
    int Resource = 0;
    int MaxResource = 100;
    int Level = 1;
    int XP = 0;                       // Cumulative earned XP; no area level cap.
    int XPReward = 0;
    bool Defending = false;
    int Stunned = 0;                  // Number of enemy actions denied.
    int BleedTurns = 0;
    int BleedDamage = 0;
    int TurnsTaken = 0;
    bool Enraged = false;
    bool HeavyTelegraphed = false;
    bool SlamTelegraphed = false;
};

struct AnimationEvent
{
    int Actor = -1;                   // -1 = player; otherwise index in Enemies.
    int Target = -1;
    AnimationId Type = AnimationId::Hurt;
    ActionId Action = ActionId::Attack;
    int Amount = 0;                   // Positive magnitude; Type supplies meaning.
    std::string Label;
    AttackCheck Check;
    std::uint64_t ReactionToken = 0;
};

const char* ClassName(ClassId value);
const char* ResourceName(ClassId value);
const char* WeaponName(ClassId value);
const char* ActionName(ActionId value);
const char* ActionDescription(ActionId value);
const char* EnemyName(EnemyKind value);
const char* AnimationName(AnimationId value);
std::vector<ActionId> ClassActions(ClassId value, int level);
std::int64_t XPForLevel(int level);
// Nominal item recovery and its actual gain after the target's missing amount
// is applied. Shared by combat, exploration, and their displayed descriptions.
int HealingDraughtAmount(int maximumHealth);
int ResourceTonicAmount();
int ConsumableRecoveryAmount(ActionId action, const Fighter& target);
// Save validation and every inventory grant share one capacity. A reward may
// fill remaining capacity; it must never remove supplies already carried.
constexpr int MaxSupplyCount = 1000;
int GrantSupplies(int& carried, int requested);

// Selected-action effects only, before enemy retaliation/bleed ticks and any
// victory level-up refill. Ranges include all five damage rolls without RNG.
// DeniedActions describes slots scheduled on a target surviving this action;
// it is not an extra slot added to an already existing shackle.
struct ActionForecast
{
    bool Available = false;
    std::string Reason;
    int Target = -1;
    int ResourceCost = 0;
    int RawDamageMin = 0, RawDamageMax = 0;
    int DamageMin = 0, DamageMax = 0;
    int HealingMin = 0, HealingMax = 0;
    int ResourceGain = 0, ResourceAfterCost = 0, ResourceAfterAction = 0;
    int BleedDamage = 0, BleedTurnsMin = 0, BleedTurnsMax = 0;
    int DeniedActionsMin = 0, DeniedActionsMax = 0;
    bool Defending = false, Escapes = false;
    bool CanKill = false, GuaranteedKill = false;
    bool CanTriggerBossTransition = false, GuaranteedBossTransition = false;
    bool UsesD20 = false;
    AttackIntent Intent = AttackIntent::Normal;
    int DC = 0, HitChancePercent = 100, CriticalChancePercent = 0;
    int OnHitDamageMin = 0, OnHitDamageMax = 0;
    int CriticalDamageMin = 0, CriticalDamageMax = 0;
    // ResourceGain / ResourceAfterAction above remain the maximum; a missed
    // weapon attack earns no resource. Legacy/innate actions have equal ends.
    int ResourceGainMin = 0, ResourceAfterActionMin = 0;
};

class CombatModel
{
public:
    explicit CombatModel(std::uint32_t seed = 1337u);
    ClassId Class = ClassId::Vampire;
    Fighter Player;
    std::vector<Fighter> Enemies;
    std::vector<std::string> Log;
    std::vector<AnimationEvent> LastAnimations;
    int HealingDraughts = 3;
    int ResourceTonics = 2;
    int Round = 0;
    int LastXPReward = 0;
    bool Unarmed = false;             // Exploration equipment state; no third bar.
    bool HasRangedWeapon = false;     // Acquired secondary; attack type is chosen per turn.

    // Start a new character; BeginBattle preserves that character's HP, XP,
    // resources, and inventory. The caller handles weapon pickup/exploration.
    void SetClass(ClassId classId, const std::string& name = "The Condemned");
    void BeginBattle(const std::vector<EnemyKind>& enemies, bool fleeAllowed = true);
    bool ResolveAction(ActionId action, int target = 0, AttackIntent intent = AttackIntent::Normal);
    ActionForecast ForecastAction(ActionId action, int target = 0, AttackIntent intent = AttackIntent::Normal) const;
    void SetDiceChecks(bool enabled) { DiceChecks = enabled; }
    bool DiceChecksEnabled() const { return DiceChecks; }
    // Configuration is not save data. Production enables these features on a
    // newly created/restored model. Never disable a live unresolved reaction.
    bool SetInteractiveReactions(bool enabled);
    bool InteractiveReactionsEnabled() const { return InteractiveReactions; }
    bool AwaitingReaction() const { return PendingReaction.Token != 0; }
    const ProjectileReaction& PendingProjectile() const { return PendingReaction; }
    // Call AT IMPACT with the first press's normalized release-to-impact time;
    // -1 means no press. Invalid/stale tokens do nothing. Appends to the current
    // replay and resumes remaining enemy actors; it never clears that replay.
    bool ResolveProjectileReaction(std::uint64_t token, float firstPressTime);
    // Configure before an encounter's first action. Phase one cannot be killed
    // past half Health: actual damage stops at the floor before a story handoff.
    bool SetBossPhases(bool enabled);
    bool BossTransitionPending() const { return PendingBossTransition; }
    bool BossSecondPhase() const { return InBossSecondPhase; }
    // One-shot acknowledgement after the presentation's room-change scene.
    // This neither heals nor grants another turn, resource or reward.
    bool ContinueBossSecondPhase();
    bool CanUse(ActionId action) const;
    int ActionCost(ActionId action) const;
    int RequiredLevel(ActionId action) const;
    bool NeedsTarget(ActionId action) const;
    std::string UnavailableReason(ActionId action) const;
    BattleStatus Status() const { return State; }
    bool BattleOver() const { return State != BattleStatus::Fighting; }
    bool Won() const { return State == BattleStatus::Victory; }
    bool Fled() const { return State == BattleStatus::Escaped; }
    bool FleeAllowed() const { return AllowFlee; }
    int AliveEnemies() const;
    int FirstLivingEnemy() const;
    int XPToNextLevel() const;
    void GrantXP(int amount);
    void RestoreAtSanctuary();

private:
    BattleStatus State = BattleStatus::Inactive;
    bool AllowFlee = true;
    bool DiceChecks = false, InteractiveReactions = false;
    bool BossPhases = false, PendingBossTransition = false, InBossSecondPhase = false;
    ProjectileReaction PendingReaction;
    std::uint64_t NextReactionToken = 1;
    std::size_t EnemyPhaseCursor = 0;
    std::uint32_t RandomState;
    std::uint32_t NextRandom();
    int VaryDamage(int base);
    void Append(const std::string& line);
    void Emit(int actor, int target, AnimationId type, ActionId action,
              int amount = 0, const std::string& label = "");
    void DamageEnemy(int index, int damage, int actor, ActionId action);
    int BossDamageFloor(const Fighter& target) const;
    void DamagePlayer(int damage, int actor, ActionId action);
    void HealPlayer(int amount, ActionId action);
    void GainResource(int amount, ActionId action);
    void EnemyPhase();
    void CheckOutcome();
    void RefreshStats(bool refill);
};
}
