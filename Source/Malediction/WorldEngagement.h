#pragma once
#include "WorldModel.h"
#include <string>
#include <vector>

namespace Malediction {
constexpr unsigned MaxWorldEngagementMembers = 3;
constexpr float WorldAllyJoinRadius = 3.f;

// Actual sampled/rendered position and current living state, captured once
// before any skirmish is interrupted. Unknown or duplicate IDs fail closed.
struct WorldEnemySnapshot {
    std::string Id;
    float X = 0, Y = 0;
    bool Present = false, Cleared = false, Defeated = false;
    float HealthFraction = 1;
};
struct WorldEnemyMemory {
    std::string Id;
    float X = 0, Y = 0;
    int Health = 0, MaxHealth = 0;
};
struct WorldEngagementMember {
    std::string PersonId, EncounterId, Name;
    EnemyKind Kind = EnemyKind::Guard;
    float X = 0, Y = 0, HealthFraction = 1;
    int StartingHealth = 0; // Filled from the real enemy template on first start.
};
struct WorldEngagementPlan {
    std::string EncounterId;
    std::vector<EnemyKind> Kinds;
    std::vector<WorldEngagementMember> Members;
    bool Ambient = false;
    explicit operator bool() const { return !EncounterId.empty() && !Kinds.empty(); }
};
enum class WorldGroupResult { Victory, Retreat, Defeat };
struct WorldGroupSettlement {
    bool Valid = false;
    std::vector<std::string> DefeatedIds;
    std::vector<WorldEnemyMemory> Survivors;
};

// Fixed authored encounters (including the boss) return their unchanged Kinds,
// with no invented Person membership. Ambient joins are a non-transitive,
// nearest-first snapshot around the leader, with stable ID tie-breaking.
WorldEngagementPlan PlanWorldEngagement(const Room& room,const Encounter& entry,
    const std::vector<WorldEnemySnapshot>& snapshots,float playerX,float playerY,
    bool cellGateOpen,float joinRadius = WorldAllyJoinRadius);
bool WorldEnemyPositionValid(const Room& room,float x,float y,bool cellGateOpen);
const WorldEnemyMemory* FindWorldEnemyMemory(const std::vector<WorldEnemyMemory>& memory,
    const std::string& id);
int WorldEnemyStartingHealth(const WorldEngagementMember& member,int maximumHealth,
    const std::vector<WorldEnemyMemory>& memory);
bool ValidateWorldEnemyMemory(const std::vector<WorldEnemyMemory>& memory,
    const std::vector<Room>& rooms,bool riotOccurred,bool cellGateOpen);
WorldGroupSettlement SettleWorldEngagement(const WorldEngagementPlan& plan,
    const std::vector<Fighter>& enemies,WorldGroupResult result);
// Atomic replacement for only the represented IDs. Other rooms/actors survive.
bool ApplyWorldGroupSettlement(const WorldEngagementPlan& plan,
    const WorldGroupSettlement& settlement,std::vector<WorldEnemyMemory>& memory);
}
