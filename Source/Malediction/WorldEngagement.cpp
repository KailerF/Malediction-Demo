#include "WorldEngagement.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace Malediction {
namespace {
const Person* FindPerson(const Room& room,const std::string& id) {
    for(const auto& person:room.People)if(person.Id==id)return &person;
    return nullptr;
}
bool PermanentlyConfined(const Room& room,const Person& person) {
    return room.Name=="Cellblock"&&IsOccupiedCellInterior(static_cast<int>(std::floor(person.X)),static_cast<int>(std::floor(person.Y)));
}
const WorldEnemySnapshot* FindSnapshot(const std::vector<WorldEnemySnapshot>& snapshots,const std::string& id) {
    const WorldEnemySnapshot* found=nullptr;
    for(const auto& snapshot:snapshots)if(snapshot.Id==id) {
        if(found)return nullptr;
        found=&snapshot;
    }
    return found;
}
bool Living(const WorldEnemySnapshot& snapshot) {
    return snapshot.Present&&!snapshot.Cleared&&!snapshot.Defeated
        &&std::isfinite(snapshot.HealthFraction)&&snapshot.HealthFraction>0&&snapshot.HealthFraction<=1;
}
}
bool WorldEnemyPositionValid(const Room& room,float x,float y,bool cellGateOpen) {
    if(!std::isfinite(x)||!std::isfinite(y)||x<=.4f||y<=.4f||x>=room.Width-.4f||y>=room.Height-.4f)return false;
    if(!TileSupportsWalking(TileAt(room,static_cast<int>(std::floor(x)),static_cast<int>(std::floor(y)))))return false;
    for(const auto& prop:room.Props)
        if(!(cellGateOpen&&prop.Id=="riot_gate")&&PropBlocksPosition(prop,x,y))return false;
    return true;
}
WorldEngagementPlan PlanWorldEngagement(const Room& room,const Encounter& entry,
    const std::vector<WorldEnemySnapshot>& snapshots,float playerX,float playerY,bool cellGateOpen,float radius) {
    WorldEngagementPlan plan;
    if(entry.Id.empty()||entry.Kinds.empty()||!std::isfinite(playerX)||!std::isfinite(playerY))return plan;
    if(entry.PersonId.empty()) {
        // Authored anonymous slots are not duplicated by surrounding People.
        plan.EncounterId=entry.Id;plan.Kinds=entry.Kinds;return plan;
    }
    if(!std::isfinite(radius)||radius<=0||radius>6.f)return plan;
    const Person* leader=FindPerson(room,entry.PersonId);
    const auto* at=FindSnapshot(snapshots,entry.PersonId);
    if(!leader||!HostilePerson(*leader)||PermanentlyConfined(room,*leader)||leader->Kind==EnemyKind::Boss||!at||!Living(*at)
        ||!WorldEnemyPositionValid(room,at->X,at->Y,cellGateOpen)
        ||!HasInteractionLine(room,playerX,playerY,at->X,at->Y,cellGateOpen))return plan;
    const auto* leaderEntry=PersonEncounter(room,*leader);
    if(!leaderEntry||leaderEntry->Id!=entry.Id||entry.Kinds.size()!=1||entry.Kinds[0]!=leader->Kind)return plan;
    auto member=[](const Person& person,const Encounter& encounter,const WorldEnemySnapshot& snapshot) {
        return WorldEngagementMember{person.Id,encounter.Id,person.Name,person.Kind,snapshot.X,snapshot.Y,snapshot.HealthFraction,0};
    };
    plan.EncounterId=entry.Id;plan.Ambient=true;
    plan.Members.push_back(member(*leader,entry,*at));
    struct Ally {float DistanceSquared;WorldEngagementMember Member;};
    std::vector<Ally> allies;
    std::set<std::string> considered{leader->Id};
    for(const Person& person:room.People) {
        if(!considered.insert(person.Id).second)continue;
        if(person.Id==leader->Id||!HostilePerson(person)||PermanentlyConfined(room,person)||person.Kind==EnemyKind::Boss
            ||person.Faction!=leader->Faction||person.Id==leader->OpponentId||person.OpponentId==leader->Id)continue;
        if((person.Kind==EnemyKind::Guard&&leader->Kind==EnemyKind::Prisoner)
            ||(person.Kind==EnemyKind::Prisoner&&leader->Kind==EnemyKind::Guard))continue;
        const auto* state=FindSnapshot(snapshots,person.Id);
        const auto* encounter=PersonEncounter(room,person);
        if(!state||!Living(*state)||!encounter||encounter->Kinds.size()!=1||encounter->Kinds[0]!=person.Kind
            ||!WorldEnemyPositionValid(room,state->X,state->Y,cellGateOpen))continue;
        const float dx=state->X-at->X,dy=state->Y-at->Y,distance=dx*dx+dy*dy;
        if(distance>radius*radius
            ||!HasInteractionLine(room,at->X,at->Y,state->X,state->Y,cellGateOpen)
            ||!HasInteractionLine(room,playerX,playerY,state->X,state->Y,cellGateOpen))continue;
        allies.push_back({distance,member(person,*encounter,*state)});
    }
    std::sort(allies.begin(),allies.end(),[](const Ally& a,const Ally& b) {
        return a.DistanceSquared==b.DistanceSquared?a.Member.PersonId<b.Member.PersonId:a.DistanceSquared<b.DistanceSquared;
    });
    for(const auto& ally:allies)if(plan.Members.size()<MaxWorldEngagementMembers)plan.Members.push_back(ally.Member);
    for(const auto& actor:plan.Members)plan.Kinds.push_back(actor.Kind);
    return plan;
}
const WorldEnemyMemory* FindWorldEnemyMemory(const std::vector<WorldEnemyMemory>& memory,const std::string& id) {
    for(const auto& entry:memory)if(entry.Id==id)return &entry;
    return nullptr;
}
int WorldEnemyStartingHealth(const WorldEngagementMember& member,int maximumHealth,const std::vector<WorldEnemyMemory>& memory) {
    if(maximumHealth<=0)return 0;
    if(const auto* saved=FindWorldEnemyMemory(memory,member.PersonId)) {
        if(saved->MaxHealth==maximumHealth)return std::clamp(saved->Health,1,maximumHealth);
        if(saved->MaxHealth>0)return std::clamp(static_cast<int>(std::ceil(static_cast<double>(saved->Health)*maximumHealth/saved->MaxHealth)),1,maximumHealth);
    }
    if(!std::isfinite(member.HealthFraction)||member.HealthFraction<=0||member.HealthFraction>1)return 0;
    return std::clamp(static_cast<int>(std::ceil(maximumHealth*static_cast<double>(member.HealthFraction))),1,maximumHealth);
}
bool ValidateWorldEnemyMemory(const std::vector<WorldEnemyMemory>& memory,const std::vector<Room>& rooms,bool riotOccurred,bool cellGateOpen) {
    if(memory.empty())return true;
    if(!riotOccurred||!cellGateOpen)return false;
    std::set<std::string> seen;
    for(const auto& saved:memory) {
        if(saved.Id.empty()||!seen.insert(saved.Id).second||saved.Health<=0||saved.Health>saved.MaxHealth)return false;
        const Room* ownRoom=nullptr;const Person* person=nullptr;
        for(const auto& room:rooms)if(const auto* candidate=FindPerson(room,saved.Id)) {
            if(person)return false;
            person=candidate;ownRoom=&room;
        }
        if(!person||!ownRoom||!HostilePerson(*person)||PermanentlyConfined(*ownRoom,*person)||person->Kind==EnemyKind::Boss||!PersonEncounter(*ownRoom,*person)
            ||!WorldEnemyPositionValid(*ownRoom,saved.X,saved.Y,cellGateOpen))return false;
        if(ownRoom->Name=="Cellblock"&&IsOccupiedCellInterior(static_cast<int>(saved.X),static_cast<int>(saved.Y)))return false;
        CombatModel model;model.BeginBattle({person->Kind});
        if(model.Enemies.empty()||saved.MaxHealth!=model.Enemies[0].MaxHealth)return false;
    }
    return true;
}
WorldGroupSettlement SettleWorldEngagement(const WorldEngagementPlan& plan,const std::vector<Fighter>& enemies,WorldGroupResult result) {
    WorldGroupSettlement out;
    if(!plan||result==WorldGroupResult::Defeat
        ||(result!=WorldGroupResult::Victory&&result!=WorldGroupResult::Retreat))return out;
    if(!plan.Ambient) {
        if(plan.Kinds.size()!=enemies.size())return out;
        for(std::size_t i=0;i<enemies.size();++i)
            if(enemies[i].Kind!=plan.Kinds[i]||enemies[i].MaxHealth<=0||enemies[i].Health<0||enemies[i].Health>enemies[i].MaxHealth
                ||(result==WorldGroupResult::Victory&&enemies[i].Health>0))return out;
        out.Valid=true;return out;
    }
    if(plan.Members.size()!=enemies.size()||plan.Kinds.size()!=enemies.size()||plan.Members.empty()
        ||plan.Members.size()>MaxWorldEngagementMembers)return out;
    std::set<std::string> seen;
    for(std::size_t i=0;i<enemies.size();++i) {
        const auto& member=plan.Members[i];const auto& enemy=enemies[i];
        if(member.PersonId.empty()||!seen.insert(member.PersonId).second||enemy.Kind!=member.Kind
            ||enemy.MaxHealth<=0||enemy.Health<0||enemy.Health>enemy.MaxHealth||(result==WorldGroupResult::Victory&&enemy.Health>0))return {};
        if(enemy.Health<=0)out.DefeatedIds.push_back(member.PersonId);
        else out.Survivors.push_back({member.PersonId,member.X,member.Y,enemy.Health,enemy.MaxHealth});
    }
    out.Valid=true;return out;
}
bool ApplyWorldGroupSettlement(const WorldEngagementPlan& plan,const WorldGroupSettlement& settlement,std::vector<WorldEnemyMemory>& memory) {
    if(!settlement.Valid||!plan)return false;
    if(!plan.Ambient)return true;
    if(settlement.DefeatedIds.size()+settlement.Survivors.size()!=plan.Members.size())return false;
    std::set<std::string> represented;
    for(const auto& member:plan.Members)represented.insert(member.PersonId);
    for(const auto& id:settlement.DefeatedIds)if(represented.erase(id)!=1)return false;
    for(const auto& survivor:settlement.Survivors) {
        if(represented.erase(survivor.Id)!=1||survivor.Health<=0||survivor.Health>survivor.MaxHealth
            ||!std::isfinite(survivor.X)||!std::isfinite(survivor.Y))return false;
    }
    if(!represented.empty())return false;
    std::vector<WorldEnemyMemory> updated;
    for(const auto& saved:memory) {
        const bool inGroup=std::any_of(plan.Members.begin(),plan.Members.end(),[&](const auto& member){return member.PersonId==saved.Id;});
        if(!inGroup)updated.push_back(saved);
    }
    updated.insert(updated.end(),settlement.Survivors.begin(),settlement.Survivors.end());
    memory.swap(updated);return true;
}
}
