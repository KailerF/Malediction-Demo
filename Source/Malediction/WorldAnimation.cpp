#include "WorldAnimation.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>

namespace Malediction
{
namespace
{
constexpr float Pi=3.14159265358979323846f;
float Clamp(float x){return std::max(0.f,std::min(1.f,x));}
float Ease(float x){x=Clamp(x);return x*x*(3-2*x);}
float Derivative(float x){return x>0&&x<1?6*x*(1-x):0;}
std::uint32_t IdentityHash(const std::string& id)
{
    std::uint32_t result=2166136261u;
    for(unsigned char c:id){result^=c;result*=16777619u;}
    return result;
}
bool ClearRoute(const Room& room,const Person& person,float dx,float dy)
{
    for(int i=0;i<=12;++i) {
        const float t=i/12.f,x=person.X+dx*t,y=person.Y+dy*t;
        if(!WorldActorPositionSafe(room,x,y))return false;
        for(const auto& other:room.People)if(other.Id!=person.Id) {
            const float ox=x-other.X,oy=y-other.Y;
            // A route never enters another authored person's body footprint.
            if(ox*ox+oy*oy<2.25f)return false;
        }
    }
    return true;
}
struct PlannedRoute {std::string Id;float X=0,Y=0;};
PlannedRoute PlanRoute(const Room& room,const Person& person)
{
    PlannedRoute result;result.Id=person.Id;
    if(person.Behaviour!=0&&person.Behaviour!=4)return result;
    const std::uint32_t hash=IdentityHash(person.Id);
    const float directions[][2]={{1,0},{0,1},{-1,0},{0,-1}};
    for(int i=0;i<4;++i) {
        const int d=static_cast<int>((hash+i)%4);
        const float x=directions[d][0]*1.10f,y=directions[d][1]*1.10f;
        if(ClearRoute(room,person,x,y)){result.X=x;result.Y=y;break;}
    }
    return result;
}
PlannedRoute RouteFor(const Room& room,const Person& person)
{
    // WorldRooms is immutable. Plan its geometry once rather than tracing
    // dozens of collision rays for every minimap/draw/input sample each frame.
    static const std::vector<std::vector<PlannedRoute>> routes=[] {
        std::vector<std::vector<PlannedRoute>> result;
        for(const auto& r:WorldRooms()) {
            std::vector<PlannedRoute> row;
            for(const auto& p:r.People)row.push_back(PlanRoute(r,p));
            result.push_back(row);
        }
        return result;
    }();
    const auto& rooms=WorldRooms();
    for(std::size_t i=0;i<rooms.size();++i)if(&rooms[i]==&room) {
        for(const auto& route:routes[i])if(route.Id==person.Id)return route;
        break;
    }
    // Foreign/test rooms are not cached, so changing their geometry cannot
    // accidentally reuse a route computed for another room at the same address.
    return PlanRoute(room,person);
}

struct SkirmishPlan {
    bool Valid=false,GuardWins=false;
    std::string GuardId,PrisonerId;
    float GuardX=0,GuardY=0,PrisonerX=0,PrisonerY=0;
    float DX=0,DY=0,Travel=0,LeadIn=0,ApproachSeconds=0;
    float RetreatStart=0,Duration=0,HurtSeconds=0,DeathSeconds=0;
    int StrikeCount=0;
    std::array<float,6> Starts{},Contacts{},Durations{};
};
int DirectionFor(float dx,float dy) {
    return std::abs(dx)>std::abs(dy)?(dx>0?1:3):(dy>0?0:2);
}
SkirmishPlan PlanSkirmish(const Room& room,const Person& person) {
    SkirmishPlan plan;
    if(person.OpponentId.empty()||person.Id.empty())return plan;
    const Person* other=nullptr;
    for(const auto& candidate:room.People)if(candidate.Id==person.OpponentId) {
        if(other)return plan; // Ambiguous persistent identity is not a partner.
        other=&candidate;
    }
    if(!other||other->OpponentId!=person.Id||other->Id==person.Id
        ||person.Behaviour!=3||other->Behaviour!=3
        ||!OpposingWorldFactions(person.Faction,other->Faction))return plan;
    const Person* guard=person.Kind==EnemyKind::Guard?&person:other;
    const Person* prisoner=person.Kind==EnemyKind::Prisoner?&person:other;
    if(guard==prisoner||guard->Kind!=EnemyKind::Guard||prisoner->Kind!=EnemyKind::Prisoner
        ||guard->Faction!=WorldFaction::Gaolers||prisoner->Faction!=WorldFaction::Prisoners)return plan;
    if(!std::isfinite(guard->X)||!std::isfinite(guard->Y)
        ||!std::isfinite(prisoner->X)||!std::isfinite(prisoner->Y))return plan;
    const float dx=prisoner->X-guard->X,dy=prisoner->Y-guard->Y;
    const float distance=std::hypot(dx,dy);
    if(distance<.9f||distance>8.f||!HasInteractionLine(room,guard->X,guard->Y,prisoner->X,prisoner->Y,true))return plan;
    plan.DX=dx/distance;plan.DY=dy/distance;
    // Both combatants close the gap. The painted weapon contact happens from
    // planted positions, so no transform-generated lunge replaces its frames.
    plan.Travel=std::max(0.f,(distance-1.2f)*.5f);
    const int steps=std::max(1,static_cast<int>(std::ceil(plan.Travel/.06f)));
    for(int i=0;i<=steps;++i) {
        const float amount=plan.Travel*static_cast<float>(i)/steps;
        const float gx=guard->X+plan.DX*amount,gy=guard->Y+plan.DY*amount;
        const float px=prisoner->X-plan.DX*amount,py=prisoner->Y-plan.DY*amount;
        if(!WorldActorPositionSafe(room,gx,gy)||!WorldActorPositionSafe(room,px,py)
            ||!HasInteractionLine(room,gx,gy,px,py,true))return SkirmishPlan{};
        for(const auto& bystander:room.People)if(bystander.Id!=guard->Id&&bystander.Id!=prisoner->Id) {
            if(std::hypot(gx-bystander.X,gy-bystander.Y)<.6f
                ||std::hypot(px-bystander.X,py-bystander.Y)<.6f)return SkirmishPlan{};
        }
    }
    plan.GuardId=guard->Id;plan.PrisonerId=prisoner->Id;
    plan.GuardX=guard->X;plan.GuardY=guard->Y;
    plan.PrisonerX=prisoner->X;plan.PrisonerY=prisoner->Y;
    // The cornered variant loses his third exchange; the composed guard can
    // prevail. This outcome is identity data, not frame-rate-dependent RNG.
    plan.GuardWins=(guard->Variant%2)==0;
    plan.StrikeCount=plan.GuardWins?5:6;
    plan.LeadIn=.65f+(IdentityHash(guard->Id)%4)*.18f;
    plan.ApproachSeconds=plan.Travel>.001f?std::max(.35f,plan.Travel/.8f):0.f;
    const CombatAnimationContext guardContext{ClassId::Vampire,EnemyKind::Guard,false,false};
    const CombatAnimationContext prisonerContext{ClassId::Vampire,EnemyKind::Prisoner,false,false};
    plan.HurtSeconds=GetCombatClip(AnimationId::Hurt,guardContext,false).Duration;
    plan.DeathSeconds=GetCombatClip(AnimationId::Death,guardContext,false).Duration;
    float clock=plan.LeadIn+plan.ApproachSeconds+.32f;
    for(int i=0;i<plan.StrikeCount;++i) {
        const bool guardAttack=(i%2)==0;
        const CombatClip clip=GetCombatClip(guardAttack?AnimationId::GuardBaton:AnimationId::PrisonerShiv,
            guardAttack?guardContext:prisonerContext,false);
        plan.Starts[i]=clock;plan.Contacts[i]=clock+clip.Duration*clip.Impact;plan.Durations[i]=clip.Duration;
        clock=std::max(clock+clip.Duration,plan.Contacts[i]+plan.HurtSeconds)+.5f;
    }
    const int last=plan.StrikeCount-1;
    plan.RetreatStart=std::max(plan.Starts[last]+plan.Durations[last],plan.Contacts[last]+plan.DeathSeconds)+.4f;
    plan.Duration=plan.RetreatStart+plan.ApproachSeconds+.35f;
    plan.Valid=true;
    return plan;
}
SkirmishPlan SkirmishFor(const Room& room,const Person& person) {
    // Active immutable rooms share validated plans across draw/interaction
    // sampling. Mutable fixtures are always planned afresh, including blockers.
    static const std::vector<std::vector<SkirmishPlan>> plans=[] {
        std::vector<std::vector<SkirmishPlan>> result;
        for(const auto& r:WorldRooms()) {
            std::vector<SkirmishPlan> row;
            for(const auto& p:r.People)row.push_back(PlanSkirmish(r,p));
            result.push_back(row);
        }
        return result;
    }();
    const auto& rooms=WorldRooms();
    for(size_t i=0;i<rooms.size();++i)if(&rooms[i]==&room)
        for(size_t p=0;p<rooms[i].People.size();++p)if(rooms[i].People[p].Id==person.Id)return plans[i][p];
    return PlanSkirmish(room,person);
}
}

WorldSkirmishMotion SampleWorldSkirmish(const Room& room,const Person& person,float elapsed)
{
    WorldSkirmishMotion result;
    if(std::isfinite(person.X))result.WorldX=person.X;
    if(std::isfinite(person.Y))result.WorldY=person.Y;
    if(!std::isfinite(elapsed))return result;
    const SkirmishPlan plan=SkirmishFor(room,person);
    if(!plan.Valid)return result;
    const float time=std::max(0.f,elapsed);
    const bool guard=person.Id==plan.GuardId;
    const bool winner=guard==plan.GuardWins;
    const float direction=guard?1.f:-1.f;
    result.Valid=true;result.Duration=plan.Duration;result.Finished=time>=plan.Duration;
    result.WinnerId=plan.GuardWins?plan.GuardId:plan.PrisonerId;
    result.LoserId=plan.GuardWins?plan.PrisonerId:plan.GuardId;
    result.Attack=guard?AnimationId::GuardBaton:AnimationId::PrisonerShiv;
    result.Facing=DirectionFor(direction*plan.DX,direction*plan.DY);
    float progress=0,velocity=0;
    if(plan.ApproachSeconds>0&&time>plan.LeadIn) {
        const float phase=(time-plan.LeadIn)/plan.ApproachSeconds;
        progress=Ease(phase);velocity=Derivative(phase)/plan.ApproachSeconds;
    } else if(plan.ApproachSeconds==0&&time>=plan.LeadIn)progress=1;
    result.TravelDistance=plan.Travel*progress;
    if(winner&&time>=plan.RetreatStart) {
        const float phase=plan.ApproachSeconds>0?(time-plan.RetreatStart)/plan.ApproachSeconds:1.f;
        const float retreat=Ease(phase);
        progress=1-retreat;velocity=plan.ApproachSeconds>0?-Derivative(phase)/plan.ApproachSeconds:0;
        result.TravelDistance=plan.Travel*(1+retreat);
        result.Facing=DirectionFor(-direction*plan.DX,-direction*plan.DY);
    }
    const float originX=guard?plan.GuardX:plan.PrisonerX,originY=guard?plan.GuardY:plan.PrisonerY;
    result.WorldX=originX+direction*plan.DX*plan.Travel*progress;
    result.WorldY=originY+direction*plan.DY*plan.Travel*progress;
    result.VelocityX=direction*plan.DX*plan.Travel*velocity;
    result.VelocityY=direction*plan.DY*plan.Travel*velocity;
    result.Speed=Clamp(std::hypot(result.VelocityX,result.VelocityY)/.8f);
    result.Walking=result.Speed>.001f;
    for(int i=0;i<plan.StrikeCount;++i) {
        const bool attackerGuard=(i%2)==0;
        if(time>=plan.Starts[i]) {result.StrikeIndex=i;result.Cycle=i/2;}
        if(time>=plan.Contacts[i]) {
            result.LastContactIndex=i;result.LastContactTime=plan.Contacts[i];
            if(guard!=attackerGuard)result.HealthFraction=std::max(0.f,result.HealthFraction-.27f);
        } else if(result.NextContactTime<0)result.NextContactTime=plan.Contacts[i];
        if(guard==attackerGuard&&time>=plan.Starts[i]&&time<plan.Starts[i]+plan.Durations[i]) {
            result.Attacking=true;result.AttackElapsed=time-plan.Starts[i];
        }
        if(guard!=attackerGuard&&time>=plan.Contacts[i]) {
            const float since=time-plan.Contacts[i];const bool lethal=i==plan.StrikeCount-1;
            if(lethal) {
                result.Defeated=true;result.HealthFraction=0;result.Reaction=AnimationId::Death;
                result.ReactionElapsed=std::min(since,plan.DeathSeconds);
                result.Reacting=since<plan.DeathSeconds;
            } else if(since<plan.HurtSeconds) {
                result.Reacting=true;result.Reaction=AnimationId::Hurt;result.ReactionElapsed=since;
            }
        }
    }
    return result;
}
bool WorldActorPositionSafe(const Room& room,float x,float y,float radius)
{
    if(!std::isfinite(x)||!std::isfinite(y)||radius<0)return false;
    // Tile-centre occupancy alone misses the end of a long pew extending into
    // an adjacent tile. Trace its measured continuous floor footprint too.
    for(const auto& prop:room.Props)
        if((prop.HalfExtentX!=0||prop.HalfExtentY!=0)&&PropBlocksPosition(prop,x,y,radius,radius))return false;
    for(int i=0;i<9;++i) {
        const float angle=(i-1)*Pi/4.f;
        const float px=x+(i==0?0:std::cos(angle)*radius),py=y+(i==0?0:std::sin(angle)*radius);
        if(!IsWalkable(room,static_cast<int>(std::floor(px)),static_cast<int>(std::floor(py))))return false;
    }
    return true;
}
bool AdvanceWorldGait(WorldGaitState& state,float previousX,float previousY,
                      float nextX,float nextY,float maximumAcceptedStep)
{
    if(!std::isfinite(state.Distance)||state.Distance<0||
       !std::isfinite(previousX)||!std::isfinite(previousY)||
       !std::isfinite(nextX)||!std::isfinite(nextY)||
       !std::isfinite(maximumAcceptedStep)||maximumAcceptedStep<=0)return false;
    const double dx=static_cast<double>(nextX)-previousX;
    const double dy=static_cast<double>(nextY)-previousY;
    const double step=std::hypot(dx,dy);
    if(step<=0||step>maximumAcceptedStep)return false;
    const double nextDistance=state.Distance+step;
    if(!std::isfinite(nextDistance))return false;
    state.Distance=nextDistance;
    return true;
}
float WorldGaitPhase(double distance,float strideTiles,float phaseOffsetCycles)
{
    if(!std::isfinite(distance)||!std::isfinite(strideTiles)||strideTiles<=0||
       !std::isfinite(phaseOffsetCycles))return 0;
    const double stride=static_cast<double>(strideTiles);
    const double cycles=std::fmod(std::fmod(distance,stride)/stride+std::fmod(phaseOffsetCycles,1.f),1.0);
    const float phase=static_cast<float>(cycles<0?cycles+1:cycles);
    return phase>=1?0:phase;
}
CombatMotion SampleWorldDistanceLocomotion(const CombatAnimationContext& context,
    float idleSeconds,double distance,float speed01,int facing,float actorPhase,
    bool reducedMotion,float strideTiles)
{
    if(!std::isfinite(idleSeconds)||!std::isfinite(distance)||!std::isfinite(speed01)||
       !std::isfinite(actorPhase)||!std::isfinite(strideTiles)||strideTiles<=0)return {};
    if(speed01<.001f)
        return SampleLocomotion(context,idleSeconds,0,facing,actorPhase,reducedMotion);
    const float phase=WorldGaitPhase(distance,strideTiles,actorPhase/(2*Pi));
    // A zero time argument avoids elapsed-clock cadence. The complete gait is
    // sampled from accepted distance; speed only controls secondary amplitude.
    return SampleLocomotion(context,0,speed01,facing,phase*2*Pi,reducedMotion);
}
WorldActorMotion SampleWorldPerson(const Room& room,const Person& person,float seconds,bool reducedMotion)
{
    WorldActorMotion result;result.X=person.X;result.Y=person.Y;
    const std::uint32_t hash=IdentityHash(person.Id);
    const float offset=(hash%1000)/1000.f,phase=offset*2*Pi;
    const CombatAnimationContext context{ClassId::Vampire,person.Kind,false,false};
    result.Social=person.Behaviour==1?SocialAction::DealCards:person.Behaviour==2?SocialAction::Drink:
        person.Behaviour==5?SocialAction::Pray:person.Behaviour==3?SocialAction::Talk:SocialAction::Idle;
    if(person.Behaviour==1&&std::sin(seconds*.47f+phase)>.77f)result.Social=SocialAction::Laugh;
    const PlannedRoute route=RouteFor(room,person);
    const float dx=route.X,dy=route.Y;
    if(dx!=0||dy!=0) {
        result.Patrolling=true;
        const float period=person.Behaviour==4?5.3f:8.f+(hash%4);
        const float raw=seconds/period+offset,p=raw-std::floor(raw);
        float progress=0,velocity=0;
        if(p>=.17f&&p<.43f){const float q=(p-.17f)/.26f;progress=Ease(q);velocity=Derivative(q)/(.26f*period);}
        else if(p>=.43f&&p<.60f)progress=1;
        else if(p>=.60f&&p<.91f){const float q=(p-.60f)/.31f;progress=1-Ease(q);velocity=-Derivative(q)/(.31f*period);}
        result.X+=dx*progress;result.Y+=dy*progress;
        result.VelocityX=dx*velocity;result.VelocityY=dy*velocity;
        result.Speed=Clamp(std::sqrt(result.VelocityX*result.VelocityX+result.VelocityY*result.VelocityY)/.65f);
        // Keep the arrived facing through each planted pause. A new facing
        // begins with actual departure, rather than snapping at cycle wrap.
        const float facingDirection=velocity!=0?velocity:(p>=.43f&&p<=.60f?1.f:-1.f);
        result.Facing=dx!=0?(dx*facingDirection>0?1:3):(dy*facingDirection>0?0:2);
        const double length=std::hypot(static_cast<double>(dx),static_cast<double>(dy));
        const auto ArcFraction=[](float cycle) {
            if(cycle<.17f)return 0.0;
            if(cycle<.43f)return static_cast<double>(Ease((cycle-.17f)/.26f));
            if(cycle<.60f)return 1.0;
            if(cycle<.91f)return 1.0+Ease((cycle-.60f)/.31f);
            return 2.0;
        };
        result.NPCTravelDistance=(2.0*std::floor(static_cast<double>(raw))+ArcFraction(p)-ArcFraction(offset))*length;
        result.GaitPhase=WorldGaitPhase(result.NPCTravelDistance,1.1f,offset);
        result.Motion=SampleWorldDistanceLocomotion(context,seconds,result.NPCTravelDistance,
            result.Speed,result.Facing,phase,reducedMotion);
    } else result.Motion=SampleSocialMotion(context,result.Social,seconds,phase,reducedMotion);
    return result;
}
}
