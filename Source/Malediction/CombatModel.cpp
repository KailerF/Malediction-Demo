#include "CombatModel.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Malediction
{
namespace
{
int Clamp(int value, int low, int high) { return std::max(low, std::min(value, high)); }
Fighter MakeEnemy(EnemyKind kind, int index)
{
    Fighter enemy;
    enemy.Kind = kind;
    enemy.Id = index;
    enemy.Name = EnemyName(kind);
    enemy.MaxResource = 0;
    switch (kind)
    {
    case EnemyKind::Guard: enemy.MaxHealth = 52; enemy.XPReward = 50; break;
    case EnemyKind::Prisoner: enemy.MaxHealth = 42; enemy.XPReward = 35; break;
    case EnemyKind::Infected: enemy.MaxHealth = 48; enemy.XPReward = 45; break;
    case EnemyKind::Undead: enemy.MaxHealth = 46; enemy.XPReward = 45; break;
    case EnemyKind::Acolyte: enemy.MaxHealth = 56; enemy.XPReward = 60; break;
    case EnemyKind::Boss: enemy.MaxHealth = 280; enemy.XPReward = 140; break;
    }
    enemy.Health = enemy.MaxHealth;
    return enemy;
}
bool IsClassAction(ClassId classId, ActionId action)
{
    switch (action)
    {
    case ActionId::Bite: case ActionId::BloodProjectile: case ActionId::LifeSiphon:
        return classId == ClassId::Vampire;
    case ActionId::Scratch: case ActionId::SavageBite: case ActionId::RendingCleave:
        return classId == ClassId::Werewolf;
    case ActionId::SoulBolt: case ActionId::StaffStrike: case ActionId::GraveDrain:
    case ActionId::SoulShackle: case ActionId::NightsVerdict:
        return classId == ClassId::Necromancer;
    default: return true;
    }
}

struct PlayerActionRules
{
    AnimationId Animation = AnimationId::DaggerSlash;
    int DamageBase = 0, FlatHealing = 0, HealingPercent = 0, ResourceGain = 0;
    int BleedTurns = 0, BleedDamage = 0, DeniedActions = 0;
    bool HealBeforeResource = false;
};
// Both resolution and the read-only forecast use this rule table. In
// particular the wolf bonus observes Rage AFTER paying the selected skill.
PlayerActionRules RulesForAction(const CombatModel& model, ActionId action, int resourceAfterCost)
{
    PlayerActionRules rules;
    switch (action)
    {
    case ActionId::Attack: case ActionId::RangedAttack:
        rules.Animation = model.Unarmed && action == ActionId::Attack ? AnimationId::UnarmedStrike : model.Class == ClassId::Vampire ? AnimationId::DaggerSlash : model.Class == ClassId::Werewolf ? AnimationId::AxeChop : AnimationId::StaffStrike;
        rules.DamageBase = model.Unarmed && action == ActionId::Attack ? (model.Class == ClassId::Vampire ? 8 : model.Class == ClassId::Werewolf ? 6 : 5)
            : model.Class == ClassId::Vampire ? 22 : model.Class == ClassId::Werewolf ? 16 : 12;
        if (action == ActionId::RangedAttack || !model.Unarmed) rules.ResourceGain = model.Class == ClassId::Werewolf ? 10 : 8;
        break;
    case ActionId::Bite: rules.Animation = AnimationId::VampireBite; rules.DamageBase = 19; rules.ResourceGain = 16; rules.FlatHealing = 5; break;
    case ActionId::BloodProjectile: rules.Animation = AnimationId::BloodProjectile; rules.DamageBase = 33; break;
    case ActionId::LifeSiphon: rules.Animation = AnimationId::LifeSiphon; rules.DamageBase = 25; rules.HealingPercent = 60; break;
    case ActionId::Scratch: rules.Animation = AnimationId::WolfScratch; rules.DamageBase = 17; rules.ResourceGain = 18; break;
    case ActionId::SavageBite: rules.Animation = AnimationId::SavageBite; rules.DamageBase = 24; rules.FlatHealing = 6; rules.BleedTurns = 2; rules.BleedDamage = 4 + model.Player.Level; break;
    case ActionId::RendingCleave: rules.Animation = AnimationId::RendingCleave; rules.DamageBase = 34; break;
    case ActionId::SoulBolt: rules.Animation = AnimationId::SoulBolt; rules.DamageBase = 23; break;
    case ActionId::StaffStrike: rules.Animation = AnimationId::StaffStrike; rules.DamageBase = 12; rules.ResourceGain = 12; break;
    case ActionId::GraveDrain: rules.Animation = AnimationId::GraveDrain; rules.DamageBase = 21; rules.HealingPercent = 55; rules.ResourceGain = 4; rules.HealBeforeResource = true; break;
    case ActionId::SoulShackle: rules.Animation = AnimationId::SoulShackle; rules.DamageBase = 18; rules.DeniedActions = 1; break;
    case ActionId::NightsVerdict: rules.Animation = AnimationId::NightsVerdict; rules.DamageBase = 43; break;
    case ActionId::Defend: rules.ResourceGain = model.Class == ClassId::Werewolf ? 15 : 10; break;
    case ActionId::HealingDraught: rules.FlatHealing = ConsumableRecoveryAmount(action, model.Player); break;
    case ActionId::ResourceTonic: rules.ResourceGain = ConsumableRecoveryAmount(action, model.Player); break;
    case ActionId::Flee: break;
    }
    if (rules.DamageBase > 0)
    {
        if (!model.Unarmed && model.Class == ClassId::Werewolf && resourceAfterCost >= 60) rules.DamageBase += 3;
        rules.DamageBase += (model.Player.Level - 1) * 3;
        // Weapon checks can miss; compensate successful equipped strikes so
        // normal attacks are a useful damage choice beside reliable innate
        // resource generators. Fists remain deliberately weak without gear.
        if (model.DiceChecksEnabled() && (action == ActionId::RangedAttack || (action == ActionId::Attack && !model.Unarmed)))
            rules.DamageBase += 8 + (model.Player.Level - 1);
    }
    return rules;
}
int DamageForRoll(int base, unsigned roll) { return std::max(1, base + static_cast<int>(roll) - 2); }
int ActionHealing(const PlayerActionRules& rules, const Fighter& player, int actualDamage)
{
    return std::min(std::max(0, player.MaxHealth - player.Health), rules.FlatHealing + actualDamage * rules.HealingPercent / 100);
}
}

AttackCheck EvaluateAttackCheck(int roll, AttackIntent intent)
{
    AttackCheck check;
    check.Intent = intent;
    if (roll < 1 || roll > 20 || (intent != AttackIntent::Normal && intent != AttackIntent::CriticalAttempt)) return check;
    check.Rolled = true;
    check.Roll = roll;
    check.DC = intent == AttackIntent::CriticalAttempt ? 14 : 7;
    check.Hit = roll != 1 && (roll == 20 || roll >= check.DC);
    check.Critical = check.Hit && (roll == 20 || intent == AttackIntent::CriticalAttempt);
    return check;
}

int HealingDraughtAmount(int maximumHealth)
{
    if (maximumHealth <= 0) return 0;
    return static_cast<int>((static_cast<std::int64_t>(maximumHealth) * 45 + 99) / 100);
}
int ResourceTonicAmount() { return 45; }
int GrantSupplies(int& carried, int requested)
{
    if (requested <= 0 || carried < 0 || carried >= MaxSupplyCount) return 0;
    const int granted = std::min(requested, MaxSupplyCount - carried);
    carried += granted;
    return granted;
}
int ConsumableRecoveryAmount(ActionId action, const Fighter& target)
{
    if (action != ActionId::HealingDraught && action != ActionId::ResourceTonic) return 0;
    const bool healing = action == ActionId::HealingDraught;
    const int capacity = healing ? target.MaxHealth : target.MaxResource;
    const int current = healing ? target.Health : target.Resource;
    if (capacity <= 0 || current < 0 || current >= capacity) return 0;
    return std::min(healing ? HealingDraughtAmount(capacity) : ResourceTonicAmount(), capacity - current);
}

const char* ClassName(ClassId value)
{
    switch (value)
    {
    case ClassId::Vampire: return "Vampire";
    case ClassId::Werewolf: return "Werewolf";
    case ClassId::Necromancer: return "Necromancer";
    }
    return "Unknown";
}
const char* ResourceName(ClassId value)
{
    switch (value)
    {
    case ClassId::Vampire: return "Blood";
    case ClassId::Werewolf: return "Rage";
    case ClassId::Necromancer: return "Magic";
    }
    return "Resource";
}
const char* WeaponName(ClassId value)
{
    switch (value)
    {
    case ClassId::Vampire: return "Blackthorn Dagger";
    case ClassId::Werewolf: return "Gallows Axe";
    case ClassId::Necromancer: return "Ossuary Staff";
    }
    return "Weapon";
}
const char* EnemyName(EnemyKind value)
{
    switch (value)
    {
    case EnemyKind::Guard: return "Corrupt Gaoler";
    case EnemyKind::Prisoner: return "Riotous Prisoner";
    case EnemyKind::Infected: return "Fevered Inmate";
    case EnemyKind::Undead: return "Failed Experiment";
    case EnemyKind::Acolyte: return "Warden's Acolyte";
    case EnemyKind::Boss: return "The Unchained";
    }
    return "Unknown";
}
const char* ActionName(ActionId value)
{
    switch (value)
    {
    case ActionId::Attack: return "Normal Attack";
    case ActionId::RangedAttack: return "Ranged Attack";
    case ActionId::Bite: return "Bite";
    case ActionId::BloodProjectile: return "Blood Projectile";
    case ActionId::LifeSiphon: return "Life Siphon";
    case ActionId::Scratch: return "Scratch";
    case ActionId::SavageBite: return "Savage Bite";
    case ActionId::RendingCleave: return "Rending Cleave";
    case ActionId::SoulBolt: return "Soul Bolt";
    case ActionId::StaffStrike: return "Staff Strike";
    case ActionId::GraveDrain: return "Grave Drain";
    case ActionId::SoulShackle: return "Soul Shackle";
    case ActionId::NightsVerdict: return "Night's Verdict";
    case ActionId::Defend: return "Defend";
    case ActionId::HealingDraught: return "Healing Draught";
    case ActionId::ResourceTonic: return "Resource Tonic";
    case ActionId::Flee: return "Flee";
    }
    return "Unknown";
}
const char* ActionDescription(ActionId value)
{
    switch (value)
    {
    case ActionId::Attack: return "Strike at close range with your class weapon, or your fists while unarmed. Uses one action.";
    case ActionId::RangedAttack: return "Fire your acquired bow, crossbow, or focus. Builds your class resource and uses one action.";
    case ActionId::Bite: return "Bite one enemy and draw 16 Blood. Restores a little Health.";
    case ActionId::BloodProjectile: return "Spend 12 Blood for a powerful ranged blood lance.";
    case ActionId::LifeSiphon: return "Spend 18 Blood to steal an enemy's Health.";
    case ActionId::Scratch: return "Rake one enemy with claws. Builds 18 Rage.";
    case ActionId::SavageBite: return "Spend 12 Rage. Bite, heal slightly, and cause two turns of bleeding.";
    case ActionId::RendingCleave: return "Spend 30 Rage for a brutal heavy axe strike.";
    case ActionId::SoulBolt: return "Spend 6 Magic to fire a concentrated bolt of souls.";
    case ActionId::StaffStrike: return "Strike with the staff and recover 12 Magic.";
    case ActionId::GraveDrain: return "Spend 12 Magic. Drain Health and recover 4 Magic.";
    case ActionId::SoulShackle: return "Level 2. Spend 18 Magic to damage an enemy and deny its next action.";
    case ActionId::NightsVerdict: return "Level 3. Spend 28 Magic for a devastating death spell.";
    case ActionId::Defend: return "Reduce incoming damage by 60% for this turn and recover resource.";
    case ActionId::HealingDraught: return "Consume one draught to restore 45% of maximum Health. Uses your turn.";
    case ActionId::ResourceTonic: return "Consume one tonic to restore 45 Blood, Rage, or Magic. Uses your turn.";
    case ActionId::Flee: return "Escape an ordinary encounter. Unavailable in the boss chamber.";
    }
    return "";
}
const char* AnimationName(AnimationId value)
{
    switch (value)
    {
    case AnimationId::DaggerSlash: return "dagger_slash";
    case AnimationId::VampireBite: return "vampire_bite";
    case AnimationId::BloodProjectile: return "blood_projectile";
    case AnimationId::LifeSiphon: return "life_siphon";
    case AnimationId::AxeChop: return "axe_chop";
    case AnimationId::WolfScratch: return "wolf_scratch";
    case AnimationId::SavageBite: return "savage_bite";
    case AnimationId::RendingCleave: return "rending_cleave";
    case AnimationId::SoulBolt: return "soul_bolt";
    case AnimationId::StaffStrike: return "staff_strike";
    case AnimationId::GraveDrain: return "grave_drain";
    case AnimationId::SoulShackle: return "soul_shackle";
    case AnimationId::NightsVerdict: return "nights_verdict";
    case AnimationId::Defend: return "defend";
    case AnimationId::Drink: return "drink";
    case AnimationId::Flee: return "flee";
    case AnimationId::GuardBaton: return "guard_baton";
    case AnimationId::PrisonerShiv: return "prisoner_shiv";
    case AnimationId::InfectedLunge: return "infected_lunge";
    case AnimationId::UndeadClaw: return "undead_claw";
    case AnimationId::AcolyteHex: return "acolyte_hex";
    case AnimationId::BossFist: return "boss_fist";
    case AnimationId::BossSlam: return "boss_slam";
    case AnimationId::BossWindup: return "boss_windup";
    case AnimationId::BossEnrage: return "boss_enrage";
    case AnimationId::Hurt: return "hurt";
    case AnimationId::Heal: return "heal";
    case AnimationId::Resource: return "resource";
    case AnimationId::Bleed: return "bleed";
    case AnimationId::Stunned: return "stunned";
    case AnimationId::Death: return "death";
    case AnimationId::Victory: return "victory";
    case AnimationId::LevelUp: return "level_up";
    case AnimationId::UnarmedStrike: return "unarmed_strike";
    case AnimationId::GuardStone: return "guard_stone";
    case AnimationId::BossStone: return "boss_stone";
    case AnimationId::Dodge: return "dodge";
    case AnimationId::Miss: return "miss";
    }
    return "idle";
}
std::vector<ActionId> ClassActions(ClassId value, int level)
{
    switch (value)
    {
    case ClassId::Vampire: return {ActionId::Bite, ActionId::BloodProjectile, ActionId::LifeSiphon};
    case ClassId::Werewolf: return {ActionId::Scratch, ActionId::SavageBite, ActionId::RendingCleave};
    case ClassId::Necromancer:
    {
        std::vector<ActionId> actions = {ActionId::SoulBolt, ActionId::StaffStrike, ActionId::GraveDrain};
        if (level >= 2) actions.push_back(ActionId::SoulShackle);
        if (level >= 3) actions.push_back(ActionId::NightsVerdict);
        return actions;
    }
    }
    return {};
}
std::int64_t XPForLevel(int level)
{
    if(level<=1)return 0;
    const std::int64_t completed=static_cast<std::int64_t>(level)-1;
    // Preserve the first thresholds (100,260), then grow each level's cost
    // by60XP:220,280,340,... Optional victories continue advancing the hero.
    if(completed>500000000)return std::numeric_limits<std::int64_t>::max();
    return 30*completed*completed+70*completed;
}

CombatModel::CombatModel(std::uint32_t seed) : RandomState(seed ? seed : 1337u)
{
    SetClass(ClassId::Vampire);
}
void CombatModel::SetClass(ClassId classId, const std::string& name)
{
    Class = classId;
    Player = Fighter();
    Player.Name = name.empty() ? "The Condemned" : name;
    HealingDraughts = 3;
    ResourceTonics = 2;
    Enemies.clear();
    Log.clear();
    LastAnimations.clear();
    Round = 0;
    LastXPReward = 0;
    PendingReaction = {};
    EnemyPhaseCursor = 0;
    PendingBossTransition = false;
    InBossSecondPhase = false;
    Unarmed = false;
    HasRangedWeapon = false;
    State = BattleStatus::Inactive;
    AllowFlee = true;
    RefreshStats(true);
    Player.Resource = Class == ClassId::Werewolf ? 0 : Class == ClassId::Vampire ? 55 : 85;
}
void CombatModel::RefreshStats(bool refill)
{
    const int level = std::max(1,Player.Level);
    Player.Level = level;
    Player.MaxResource = 100;
    Player.MaxHealth = Class == ClassId::Werewolf ? 125 + 20 * (level - 1)
                     : Class == ClassId::Vampire ? 78 + 14 * (level - 1)
                     : 72 + 12 * (level - 1);
    Player.Health = refill ? Player.MaxHealth : Clamp(Player.Health, 0, Player.MaxHealth);
    Player.Resource = refill ? Player.MaxResource : Clamp(Player.Resource, 0, Player.MaxResource);
}
std::uint32_t CombatModel::NextRandom()
{
    // Tiny reproducible RNG keeps combat replays portable across standard libraries.
    RandomState ^= RandomState << 13;
    RandomState ^= RandomState >> 17;
    RandomState ^= RandomState << 5;
    return RandomState;
}
int CombatModel::VaryDamage(int base)
{
    return DamageForRoll(base, NextRandom() % 5);
}
void CombatModel::Append(const std::string& line)
{
    Log.push_back(line);
    if (Log.size() > 120) Log.erase(Log.begin());
}
void CombatModel::Emit(int actor, int target, AnimationId type, ActionId action, int amount,
                       const std::string& label)
{
    AnimationEvent event;
    event.Actor = actor; event.Target = target; event.Type = type; event.Action = action;
    event.Amount = amount; event.Label = label;
    LastAnimations.push_back(event);
}
void CombatModel::BeginBattle(const std::vector<EnemyKind>& enemies, bool fleeAllowed)
{
    Enemies.clear();
    LastAnimations.clear();
    Log.clear();
    Round = 0;
    LastXPReward = 0;
    PendingReaction = {};
    EnemyPhaseCursor = 0;
    PendingBossTransition = false;
    InBossSecondPhase = false;
    AllowFlee = fleeAllowed;
    Player.Defending = false;
    Player.Stunned = 0;
    Player.BleedTurns = 0;
    Player.BleedDamage = 0;
    for (std::size_t index = 0; index < enemies.size(); ++index)
    {
        Enemies.push_back(MakeEnemy(enemies[index], static_cast<int>(index)));
        if (enemies[index] == EnemyKind::Boss) AllowFlee = false;
    }
    State = Player.Health <= 0 ? BattleStatus::Defeat : BattleStatus::Fighting;
    Append("One action per turn. Choose a target, then act.");
    if (!Enemies.empty() && Enemies[0].Kind == EnemyKind::Boss)
        Append("The Unchained towers over the shattered gate. Watch for its windups.");
    CheckOutcome();
}
int CombatModel::AliveEnemies() const
{
    int alive = 0;
    for (const Fighter& enemy : Enemies) if (enemy.Health > 0) ++alive;
    return alive;
}
int CombatModel::FirstLivingEnemy() const
{
    for (std::size_t index = 0; index < Enemies.size(); ++index)
        if (Enemies[index].Health > 0) return static_cast<int>(index);
    return -1;
}
bool CombatModel::NeedsTarget(ActionId action) const
{
    return action != ActionId::Defend && action != ActionId::HealingDraught
        && action != ActionId::ResourceTonic && action != ActionId::Flee;
}
int CombatModel::RequiredLevel(ActionId action) const
{
    return action == ActionId::SoulShackle ? 2 : action == ActionId::NightsVerdict ? 3 : 1;
}
int CombatModel::ActionCost(ActionId action) const
{
    switch (action)
    {
    case ActionId::BloodProjectile: return 12;
    case ActionId::LifeSiphon: return 18;
    case ActionId::SavageBite: return 12;
    case ActionId::RendingCleave: return 30;
    case ActionId::SoulBolt: return 6;
    case ActionId::GraveDrain: return 12;
    case ActionId::SoulShackle: return 18;
    case ActionId::NightsVerdict: return 28;
    default: return 0;
    }
}
std::string CombatModel::UnavailableReason(ActionId action) const
{
    if (State != BattleStatus::Fighting) return "The battle is over.";
    if (PendingBossTransition) return "The Unchained is breaking into the lower ward. Wait for the battle to resume.";
    if (AwaitingReaction()) return "React to the incoming projectile before choosing another action.";
    if (static_cast<int>(action) < static_cast<int>(ActionId::Attack) || static_cast<int>(action) > static_cast<int>(ActionId::RangedAttack)) return "Unknown action.";
    if (!IsClassAction(Class, action)) return "This skill belongs to another class.";
    if (action == ActionId::RangedAttack && !HasRangedWeapon)
        return "Recover the Armory secondary weapon to use a ranged attack.";
    if (Unarmed && (action == ActionId::StaffStrike || action == ActionId::RendingCleave))
        return "Find your class weapon before using this weapon skill. Your innate powers still work.";
    if (Player.Level < RequiredLevel(action)) return "Requires level " + std::to_string(RequiredLevel(action)) + ".";
    if (Player.Resource < ActionCost(action)) return "Not enough " + std::string(ResourceName(Class)) + ".";
    if (action == ActionId::HealingDraught && HealingDraughts <= 0) return "No Healing Draughts remain.";
    if (action == ActionId::ResourceTonic && ResourceTonics <= 0) return "No Resource Tonics remain.";
    if (action == ActionId::HealingDraught && ConsumableRecoveryAmount(action, Player) <= 0) return "Your Health is already full.";
    if (action == ActionId::ResourceTonic && ConsumableRecoveryAmount(action, Player) <= 0) return "Your " + std::string(ResourceName(Class)) + " is already full.";
    if (action == ActionId::Flee && !AllowFlee) return "There is no escape from this encounter.";
    return "";
}
bool CombatModel::CanUse(ActionId action) const { return UnavailableReason(action).empty(); }

ActionForecast CombatModel::ForecastAction(ActionId action, int target, AttackIntent intent) const
{
    ActionForecast forecast;
    forecast.Intent = intent;
    forecast.ResourceCost = ActionCost(action);
    forecast.Reason = UnavailableReason(action);
    if (!forecast.Reason.empty()) return forecast;
    const bool weaponAttack = action == ActionId::Attack || action == ActionId::RangedAttack;
    if ((intent != AttackIntent::Normal && intent != AttackIntent::CriticalAttempt)
        || (intent == AttackIntent::CriticalAttempt && (!DiceChecks || !weaponAttack)))
    {
        forecast.Reason = "Critical attempts are available only for d20 normal or ranged attacks.";
        return forecast;
    }
    if (NeedsTarget(action) && (target < 0 || target >= static_cast<int>(Enemies.size()) || Enemies[target].Health <= 0))
    {
        forecast.Reason = "Choose a living target.";
        return forecast;
    }
    forecast.Available = true;
    forecast.Target = NeedsTarget(action) ? target : -1;
    forecast.ResourceAfterCost = Player.Resource - forecast.ResourceCost;
    const auto rules = RulesForAction(*this, action, forecast.ResourceAfterCost);
    forecast.ResourceGain = std::min(rules.ResourceGain, std::max(0, Player.MaxResource - forecast.ResourceAfterCost));
    forecast.ResourceAfterAction = forecast.ResourceAfterCost + forecast.ResourceGain;
    forecast.ResourceGainMin = forecast.ResourceGain;
    forecast.ResourceAfterActionMin = forecast.ResourceAfterAction;
    forecast.Defending = action == ActionId::Defend;
    forecast.Escapes = action == ActionId::Flee;
    if (rules.DamageBase > 0)
    {
        const int phaseFloor = BossDamageFloor(Enemies[target]);
        const int availableDamage = std::max(0, Enemies[target].Health - phaseFloor);
        forecast.RawDamageMin = DamageForRoll(rules.DamageBase, 0);
        forecast.RawDamageMax = DamageForRoll(rules.DamageBase, 4);
        forecast.DamageMin = std::min(availableDamage, forecast.RawDamageMin);
        forecast.DamageMax = std::min(availableDamage, forecast.RawDamageMax);
        forecast.CanKill = forecast.DamageMax >= Enemies[target].Health;
        forecast.GuaranteedKill = forecast.DamageMin >= Enemies[target].Health;
        forecast.BleedDamage = rules.BleedDamage;
        forecast.BleedTurnsMin = forecast.CanKill ? 0 : rules.BleedTurns;
        forecast.BleedTurnsMax = forecast.GuaranteedKill ? 0 : rules.BleedTurns;
        forecast.DeniedActionsMin = forecast.CanKill ? 0 : rules.DeniedActions;
        forecast.DeniedActionsMax = forecast.GuaranteedKill ? 0 : rules.DeniedActions;
        forecast.OnHitDamageMin = forecast.DamageMin;
        forecast.OnHitDamageMax = forecast.DamageMax;
        if (DiceChecks && weaponAttack)
        {
            forecast.UsesD20 = true;
            forecast.DC = intent == AttackIntent::CriticalAttempt ? 14 : 7;
            forecast.HitChancePercent = intent == AttackIntent::CriticalAttempt ? 35 : 70;
            forecast.CriticalChancePercent = intent == AttackIntent::CriticalAttempt ? 35 : 5;
            forecast.CriticalDamageMin = std::min(availableDamage, forecast.RawDamageMin * 2);
            forecast.CriticalDamageMax = std::min(availableDamage, forecast.RawDamageMax * 2);
            if (intent == AttackIntent::CriticalAttempt)
            {
                forecast.OnHitDamageMin = forecast.CriticalDamageMin;
                forecast.OnHitDamageMax = forecast.CriticalDamageMax;
            }
            forecast.RawDamageMin = 0;
            forecast.RawDamageMax *= 2;
            forecast.DamageMin = 0;
            forecast.DamageMax = forecast.CriticalDamageMax;
            forecast.CanKill = forecast.DamageMax >= Enemies[target].Health;
            forecast.GuaranteedKill = false;
            forecast.ResourceGainMin = 0;
            forecast.ResourceAfterActionMin = forecast.ResourceAfterCost;
        }
        if (phaseFloor > 0)
        {
            forecast.CanTriggerBossTransition = forecast.DamageMax >= availableDamage;
            forecast.GuaranteedBossTransition = !forecast.UsesD20 && forecast.DamageMin >= availableDamage;
        }
    }
    forecast.HealingMin = ActionHealing(rules, Player, forecast.DamageMin);
    forecast.HealingMax = ActionHealing(rules, Player, forecast.DamageMax);
    return forecast;
}
int CombatModel::BossDamageFloor(const Fighter& target) const
{
    return BossPhases && !InBossSecondPhase && target.Kind == EnemyKind::Boss
        ? std::max(1, target.MaxHealth / 2 + target.MaxHealth % 2) : 0;
}

void CombatModel::DamageEnemy(int index, int damage, int actor, ActionId action)
{
    Fighter& target = Enemies[index];
    const int phaseFloor = BossDamageFloor(target);
    const int dealt = std::min(std::max(0, target.Health - phaseFloor), std::max(0, damage));
    target.Health -= dealt;
    Emit(actor, index, action == ActionId::SavageBite && actor != -1 ? AnimationId::Bleed : AnimationId::Hurt,
         action, dealt, "-" + std::to_string(dealt));
    Append(target.Name + " takes " + std::to_string(dealt) + " damage.");
    if (phaseFloor > 0 && target.Health <= phaseFloor)
    {
        PendingBossTransition = true;
        Player.Defending = false;
        Append("The Unchained tears through the masonry. The fight is moving to the lower ward.");
    }
    if (target.Health <= 0)
    {
        target.Stunned = 0;
        target.BleedTurns = 0;
        Emit(index, index, AnimationId::Death, action);
        Append(target.Name + " falls.");
    }
}
void CombatModel::DamagePlayer(int damage, int actor, ActionId action)
{
    const int mitigated = Player.Defending ? std::max(1, damage * 40 / 100) : damage;
    const int dealt = std::min(Player.Health, std::max(0, mitigated));
    Player.Health -= dealt;
    Emit(actor, -1, AnimationId::Hurt, action, dealt, "-" + std::to_string(dealt));
    Append(Player.Name + " takes " + std::to_string(dealt) + (Player.Defending ? " damage (guarded)." : " damage."));
    if (Class == ClassId::Werewolf && dealt > 0) GainResource(5, action);
    if (Player.Health <= 0) Emit(-1, -1, AnimationId::Death, action);
}
void CombatModel::HealPlayer(int amount, ActionId action)
{
    const int healed = std::min(std::max(0, amount), Player.MaxHealth - Player.Health);
    Player.Health += healed;
    if (healed > 0)
    {
        Emit(-1, -1, AnimationId::Heal, action, healed, "+" + std::to_string(healed));
        Append(Player.Name + " recovers " + std::to_string(healed) + " Health.");
    }
}
void CombatModel::GainResource(int amount, ActionId action)
{
    const int gained = std::min(std::max(0, amount), Player.MaxResource - Player.Resource);
    Player.Resource += gained;
    if (gained > 0)
        Emit(-1, -1, AnimationId::Resource, action, gained,
             "+" + std::to_string(gained) + " " + ResourceName(Class));
}

bool CombatModel::ResolveAction(ActionId action, int target, AttackIntent intent)
{
    // Invalid choices never consume a turn, resource, item, or the previous replay.
    if (!CanUse(action)) return false;
    if (NeedsTarget(action) && (target < 0 || target >= static_cast<int>(Enemies.size()) || Enemies[target].Health <= 0))
        return false;
    const bool weaponAttack = action == ActionId::Attack || action == ActionId::RangedAttack;
    if ((intent != AttackIntent::Normal && intent != AttackIntent::CriticalAttempt)
        || (intent == AttackIntent::CriticalAttempt && (!DiceChecks || !weaponAttack))) return false;
    const auto rules = RulesForAction(*this, action, Player.Resource - ActionCost(action));
    LastAnimations.clear();
    EnemyPhaseCursor = 0;
    Player.Defending = false;
    Player.Resource -= ActionCost(action);
    ++Round;
    Append("Turn " + std::to_string(Round) + ": " + ActionName(action) + ".");
    if (action == ActionId::Flee)
    {
        State = BattleStatus::Escaped;
        Emit(-1, -1, AnimationId::Flee, action);
        Append("You slip away through the smoke.");
        return true;
    }
    if (action == ActionId::Defend)
    {
        Player.Defending = true;
        Emit(-1, -1, AnimationId::Defend, action);
        GainResource(rules.ResourceGain, action);
        Append("You brace for the enemy's action.");
    }
    else if (action == ActionId::HealingDraught)
    {
        --HealingDraughts;
        Emit(-1, -1, AnimationId::Drink, action);
        HealPlayer(ActionHealing(rules, Player, 0), action);
    }
    else if (action == ActionId::ResourceTonic)
    {
        --ResourceTonics;
        Emit(-1, -1, AnimationId::Drink, action);
        GainResource(rules.ResourceGain, action);
    }
    else
    {
        AttackCheck check;
        if (DiceChecks && weaponAttack)
        {
            // Xorshift produces 1..UINT32_MAX. Reject the top incomplete bin
            // before mapping to twenty faces; every d20 face is equally likely.
            const std::uint32_t limit = std::numeric_limits<std::uint32_t>::max()
                - std::numeric_limits<std::uint32_t>::max() % 20u;
            std::uint32_t value;
            do { value = NextRandom(); } while (value > limit);
            check = EvaluateAttackCheck(static_cast<int>((value - 1u) % 20u) + 1, intent);
            Append("d20 " + std::to_string(check.Roll) + " vs DC " + std::to_string(check.DC)
                + (check.Critical ? ": critical hit." : check.Hit ? ": hit." : ": miss."));
        }
        const int beforeHealth = Enemies[target].Health;
        const bool hit = !check.Rolled || check.Hit;
        const int damage = hit ? VaryDamage(rules.DamageBase) * (check.Critical ? 2 : 1) : 0;
        Emit(-1, target, rules.Animation, action, damage, Unarmed && action == ActionId::Attack ? "Bare-handed strike" : ActionName(action));
        LastAnimations.back().Check = check;
        if (hit) DamageEnemy(target, damage, -1, action);
        else Emit(-1, target, AnimationId::Miss, action, 0, "Miss");
        const int actualDamage = beforeHealth - Enemies[target].Health;
        if (rules.HealBeforeResource) HealPlayer(ActionHealing(rules, Player, actualDamage), action);
        if (hit) GainResource(rules.ResourceGain, action);
        if (!rules.HealBeforeResource) HealPlayer(ActionHealing(rules, Player, actualDamage), action);
        if (rules.BleedTurns > 0)
        {
            if (Enemies[target].Health > 0)
            {
                Enemies[target].BleedTurns = rules.BleedTurns;
                Enemies[target].BleedDamage = rules.BleedDamage;
                Append(Enemies[target].Name + " is bleeding for two turns.");
            }
        }
        if (rules.DeniedActions > 0 && Enemies[target].Health > 0)
        {
            Enemies[target].Stunned = rules.DeniedActions;
            Append(Enemies[target].Name + " is shackled and will lose its next action.");
        }
    }
    CheckOutcome();
    if (State == BattleStatus::Fighting && !PendingBossTransition) EnemyPhase();
    if (!AwaitingReaction()) Player.Defending = false;
    CheckOutcome();
    return true;
}

void CombatModel::EnemyPhase()
{
    if (PendingBossTransition || AwaitingReaction()) return;
    for (; EnemyPhaseCursor < Enemies.size() && Player.Health > 0; )
    {
        const std::size_t index = EnemyPhaseCursor++;
        Fighter& enemy = Enemies[index];
        if (enemy.Health <= 0) continue;
        if (enemy.BleedTurns > 0)
        {
            --enemy.BleedTurns;
            DamageEnemy(static_cast<int>(index), enemy.BleedDamage, static_cast<int>(index), ActionId::SavageBite);
            if (PendingBossTransition) return;
            if (enemy.Health <= 0) continue;
        }
        if (enemy.Stunned > 0)
        {
            --enemy.Stunned;
            Emit(static_cast<int>(index), static_cast<int>(index), AnimationId::Stunned, ActionId::SoulShackle,
                 0, "Action denied");
            Append(enemy.Name + " struggles against the shackles. Its action is denied.");
            continue;
        }
        ++enemy.TurnsTaken;
        AnimationId animation = AnimationId::GuardBaton;
        int damage = 9;
        switch (enemy.Kind)
        {
        case EnemyKind::Guard:
            animation = InteractiveReactions && enemy.TurnsTaken % 3 == 0 ? AnimationId::GuardStone : AnimationId::GuardBaton;
            damage = animation == AnimationId::GuardStone ? 12 : 10;
            break;
        case EnemyKind::Prisoner: animation = AnimationId::PrisonerShiv; damage = 8; break;
        case EnemyKind::Infected: animation = AnimationId::InfectedLunge; damage = 10; break;
        case EnemyKind::Undead: animation = AnimationId::UndeadClaw; damage = 9; break;
        case EnemyKind::Acolyte: animation = AnimationId::AcolyteHex; damage = 12; break;
        case EnemyKind::Boss:
        {
            if (!enemy.Enraged && enemy.Health * 100 <= enemy.MaxHealth * 35)
            {
                enemy.Enraged = true;
                Emit(static_cast<int>(index), static_cast<int>(index), AnimationId::BossEnrage, ActionId::Attack,
                     0, "Enraged");
                Append("The Unchained tears its stitches. Its blows grow stronger!");
                // Enraging is this turn's one boss action; pending windups stay visible.
                continue;
            }
            if (enemy.HeavyTelegraphed || enemy.SlamTelegraphed)
            {
                const bool slam = enemy.SlamTelegraphed;
                animation = slam ? AnimationId::BossSlam : AnimationId::BossFist;
                damage = slam ? 29 : 25;
                enemy.HeavyTelegraphed = false;
                enemy.SlamTelegraphed = false;
                Append(slam ? "The Unchained smashes the floor!" : "The Unchained's hammering fist crashes down!");
            }
            else if (enemy.TurnsTaken % 3 == 2)
            {
                enemy.SlamTelegraphed = enemy.TurnsTaken % 2 == 0;
                enemy.HeavyTelegraphed = !enemy.SlamTelegraphed;
                Emit(static_cast<int>(index), -1, AnimationId::BossWindup, ActionId::Attack,
                     0, enemy.SlamTelegraphed ? "SLAM NEXT TURN - DEFEND" : "HEAVY FIST NEXT TURN - DEFEND");
                Append(enemy.SlamTelegraphed ? "The Unchained raises both arms. A SLAM is coming - Defend!"
                                           : "The Unchained draws back its fist. A HEAVY BLOW is coming - Defend!");
                continue;
            }
            else
            {
                animation = InteractiveReactions && enemy.TurnsTaken % 6 == 4 ? AnimationId::BossStone : AnimationId::BossFist;
                damage = animation == AnimationId::BossStone ? 18 : 12;
            }
            if (enemy.Enraged) damage += 5;
            break;
        }
        }
        damage = VaryDamage(damage);
        Emit(static_cast<int>(index), -1, animation, ActionId::Attack, damage, enemy.Name);
        if (InteractiveReactions && (animation == AnimationId::GuardStone || animation == AnimationId::BossStone
            || animation == AnimationId::AcolyteHex))
        {
            PendingReaction = {};
            PendingReaction.Token = NextReactionToken++;
            if (NextReactionToken == 0) ++NextReactionToken;
            PendingReaction.Actor = static_cast<int>(index);
            PendingReaction.EventIndex = static_cast<int>(LastAnimations.size()) - 1;
            PendingReaction.RawDamage = damage;
            PendingReaction.Animation = animation;
            LastAnimations.back().ReactionToken = PendingReaction.Token;
            Append(enemy.Name + " launches a projectile. Dodge just before impact.");
            // No HP, Rage, death or outcome is committed for this projectile.
            // Later enemies wait for exactly one resolution at visual impact.
            return;
        }
        DamagePlayer(damage, static_cast<int>(index), ActionId::Attack);
    }
}

bool CombatModel::SetInteractiveReactions(bool enabled)
{
    if (AwaitingReaction() && enabled != InteractiveReactions) return false;
    InteractiveReactions = enabled;
    return true;
}

bool CombatModel::SetBossPhases(bool enabled)
{
    if (enabled != BossPhases && (PendingBossTransition || InBossSecondPhase || AwaitingReaction()
        || (State == BattleStatus::Fighting && Round > 0))) return false;
    BossPhases = enabled;
    return true;
}

bool CombatModel::ContinueBossSecondPhase()
{
    if (!BossPhases || !PendingBossTransition || InBossSecondPhase || AwaitingReaction()
        || State != BattleStatus::Fighting) return false;
    PendingBossTransition = false;
    InBossSecondPhase = true;
    // Crossing the room replaces the rest of this enemy response. The next
    // selected player action resets the cursor normally; no hidden attack runs
    // behind the scene or on its acknowledgement.
    EnemyPhaseCursor = Enemies.size();
    return true;
}

bool CombatModel::ResolveProjectileReaction(std::uint64_t token, float firstPressTime)
{
    if (!AwaitingReaction() || token == 0 || token != PendingReaction.Token || State != BattleStatus::Fighting)
        return false;
    const ProjectileReaction resolved = PendingReaction;
    const bool dodged = std::isfinite(firstPressTime) && firstPressTime >= resolved.WindowOpen
        && firstPressTime <= resolved.WindowClose;
    PendingReaction = {};
    if (dodged)
    {
        Emit(-1, -1, AnimationId::Dodge, ActionId::Attack, 0, "Dodged");
        LastAnimations.back().ReactionToken = resolved.Token;
        Append(Player.Name + " dodges the projectile.");
    }
    else
    {
        const std::size_t firstResult = LastAnimations.size();
        DamagePlayer(resolved.RawDamage, resolved.Actor, ActionId::Attack);
        for (std::size_t index = firstResult; index < LastAnimations.size(); ++index)
            LastAnimations[index].ReactionToken = resolved.Token;
        Append(firstPressTime < 0 ? "No dodge attempted." : !std::isfinite(firstPressTime) ? "Invalid dodge timing."
            : firstPressTime < resolved.WindowOpen ? "Dodge was too early." : "Dodge was too late.");
    }
    CheckOutcome();
    if (State == BattleStatus::Fighting) EnemyPhase();
    if (!AwaitingReaction()) Player.Defending = false;
    CheckOutcome();
    return true;
}
void CombatModel::CheckOutcome()
{
    if (State != BattleStatus::Fighting) return;
    if (Player.Health <= 0)
    {
        State = BattleStatus::Defeat;
        Append("The prison claims another soul. Load your last sanctuary save or try again.");
        return;
    }
    if (AliveEnemies() == 0)
    {
        State = BattleStatus::Victory;
        LastXPReward = 0;
        for (const Fighter& enemy : Enemies) LastXPReward += enemy.XPReward;
        Emit(-1, -1, AnimationId::Victory, ActionId::Attack, LastXPReward, "Victory");
        Append("Victory. Gained " + std::to_string(LastXPReward) + " XP.");
        GrantXP(LastXPReward);
    }
}
int CombatModel::XPToNextLevel() const
{
    if(Player.Level==std::numeric_limits<int>::max())return std::numeric_limits<int>::max();
    const std::int64_t remaining=std::max<std::int64_t>(0,XPForLevel(Player.Level+1)-Player.XP);
    return static_cast<int>(std::min<std::int64_t>(remaining,std::numeric_limits<int>::max()));
}
void CombatModel::GrantXP(int amount)
{
    if (amount <= 0) return;
    Player.XP=static_cast<int>(std::min<std::int64_t>(std::numeric_limits<int>::max(),
        static_cast<std::int64_t>(std::max(0,Player.XP))+amount));
    while (Player.Level<std::numeric_limits<int>::max()&&Player.XP>=XPForLevel(Player.Level+1))
    {
        ++Player.Level;
        RefreshStats(true);
        Emit(-1, -1, AnimationId::LevelUp, ActionId::Attack, Player.Level,
             "Level " + std::to_string(Player.Level));
        Append("Level " + std::to_string(Player.Level) + "! Health and " + ResourceName(Class) + " restored.");
        if (Class == ClassId::Necromancer&&(Player.Level==2||Player.Level==3))
            Append(Player.Level == 2 ? "Learned Soul Shackle: deny an enemy's action."
                                    : "Learned Night's Verdict: unleash the grave's judgment.");
    }
}
void CombatModel::RestoreAtSanctuary()
{
    RefreshStats(true);
    Player.Defending = false;
    Player.Stunned = 0;
    Player.BleedTurns = 0;
    Player.BleedDamage = 0;
    // Resupply prevents a failed boss attempt from exhausting a saved character.
    HealingDraughts = std::max(HealingDraughts, 3);
    ResourceTonics = std::max(ResourceTonics, 2);
}
}
