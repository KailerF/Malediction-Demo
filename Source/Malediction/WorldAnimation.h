#pragma once
#include "CombatAnimation.h"
#include "WorldModel.h"

namespace Malediction
{
struct WorldActorMotion
{
    float X=0,Y=0,VelocityX=0,VelocityY=0;
    float Speed=0; // Normalized gait speed, not gameplay displacement.
    double NPCTravelDistance=0; // Accepted route arc-length since world time zero, in tiles.
    float GaitPhase=0; // Distance-driven normalized cycle, held during route pauses.
    int Facing=0;
    bool Patrolling=false;
    SocialAction Social=SocialAction::Idle;
    CombatMotion Motion;
};

struct WorldGaitState
{
    double Distance=0; // Total actual accepted displacement; reversing still adds distance.
};

// A finite, shared guard/prisoner exchange. Both participants must receive the
// same pair-local elapsed time. A caller pauses that clock while either actor
// is in player combat, and persists LoserId only after Finished becomes true.
// These values position complete authored sprites; they do not deform bodies.
struct WorldSkirmishMotion
{
    bool Valid=false,Walking=false,Attacking=false,Reacting=false;
    bool Defeated=false,Finished=false;
    float WorldX=0,WorldY=0,VelocityX=0,VelocityY=0,Speed=0;
    double TravelDistance=0;
    int Facing=0,Cycle=0,StrikeIndex=-1,LastContactIndex=-1;
    float AttackElapsed=0,ReactionElapsed=0,Duration=0;
    float LastContactTime=-1,NextContactTime=-1,HealthFraction=1;
    AnimationId Attack=AnimationId::GuardBaton,Reaction=AnimationId::Hurt;
    std::string WinnerId,LoserId;
};
WorldSkirmishMotion SampleWorldSkirmish(const Room& room,const Person& person,float elapsed);
// A rejected/blocked/teleported step leaves state untouched. The caller supplies
// actual before/after positions after collision, never an intended input vector.
bool AdvanceWorldGait(WorldGaitState& state,float previousX,float previousY,
                      float nextX,float nextY,float maximumAcceptedStep=1.5f);
float WorldGaitPhase(double distance,float strideTiles=1.1f,float phaseOffsetCycles=0);
CombatMotion SampleWorldDistanceLocomotion(const CombatAnimationContext& context,
    float idleSeconds,double distance,float speed01,int facing,float actorPhase=0,
    bool reducedMotion=false,float strideTiles=1.1f);

// Deterministic presentation position. The same sampled X/Y must be used by
// rendering, minimap, F/E distance and LOS; the persistent identity remains Id.
// Routes remain within1.15tiles of the authored post and never cross blockers.
WorldActorMotion SampleWorldPerson(const Room& room,const Person& person,float seconds,
                                  bool reducedMotion=false);
bool WorldActorPositionSafe(const Room& room,float x,float y,float radius=.18f);
}
