#pragma once
#include "WorldAnimation.h"
#include <algorithm>

namespace Malediction
{
// Dedicated world art has four real painted views and four locomotion keys:
// columns Front/East/Back/West, rows Idle/Left-lead/Passing/Right-lead.
// Combat and social artwork remains on the original sheets so weapon poses,
// injuries and measured card/mug attachments keep their original anatomy.
inline constexpr int WorldActorSheetCount=7;
inline constexpr const char* WorldActorSheetNames[WorldActorSheetCount]={
    "guard_world_atlas","rioter_world_atlas","experiment_world_atlas",
    "unbound_world_atlas","acolyte_world_atlas","infected_world_atlas",
    "inmate_world_atlas"
};
struct WorldActorSprite
{
    const char* Sheet="enemies_atlas";
    int Cell=0;
    CombatMotion Motion;
    bool Flip=false;
    bool Directional=false;
};
inline int WorldActorSheetIndex(EnemyKind kind,bool civilian=false)
{
    if(civilian&&kind==EnemyKind::Prisoner)return 6;
    switch(kind) {
    case EnemyKind::Guard:return 0;
    case EnemyKind::Prisoner:return 1;
    case EnemyKind::Undead:return 2;
    case EnemyKind::Boss:return 3;
    case EnemyKind::Acolyte:return 4;
    case EnemyKind::Infected:return 5;
    }
    return 0;
}
inline WorldActorSprite SelectWorldActorSprite(EnemyKind kind,bool civilian,
    const CombatMotion& motion,int facing,float speed,SocialAction social=SocialAction::Idle)
{
    WorldActorSprite result;result.Motion=motion;
    facing=std::max(0,std::min(3,facing));
    if(social!=SocialAction::Idle) {
        const bool additional=(civilian&&kind==EnemyKind::Prisoner)||kind==EnemyKind::Acolyte||kind==EnemyKind::Infected;
        const int column=civilian&&kind==EnemyKind::Prisoner?3:
            kind==EnemyKind::Acolyte?0:kind==EnemyKind::Infected?1:
            kind==EnemyKind::Guard?0:kind==EnemyKind::Prisoner?1:kind==EnemyKind::Boss?3:2;
        result.Sheet=additional?"additional_enemies_atlas":"enemies_atlas";
        result.Cell=std::max(0,std::min(3,motion.Cell))*4+column;
        result.Flip=facing==1;
        return result;
    }
    result.Sheet=WorldActorSheetNames[WorldActorSheetIndex(kind,civilian)];
    result.Directional=true;
    int row=0;
    if(speed>.001f) {
        // Use exactly the existing sampler's cadence and phase. An independent
        // clock here would let the painted lead foot disagree with its joints.
        const float amplitude=facing==1||facing==3?18.f:8.f;
        const float step=motion.Rig.LeftHip/amplitude/(facing==3?-1.f:1.f);
        row=step>.30f?1:step<-.30f?3:2;
        CombatRig& rig=result.Motion.Rig;
        rig.LeftHip*=.35f;rig.RightHip*=.35f;
        rig.LeftKnee*=.35f;rig.RightKnee*=.35f;
        rig.LeftFootLift*=.35f;rig.RightFootLift*=.35f;
        rig.LeftFootSlide*=.35f;rig.RightFootSlide*=.35f;
        rig.ArmSwing*=.5f;rig.RearArmSwing*=.5f;rig.ForearmSwing*=.5f;
    }
    result.Cell=row*4+facing;
    result.Motion.Cell=result.Motion.NextCell=result.Cell;
    result.Motion.PoseBlend=0;
    return result;
}
inline WorldActorSprite SelectWorldActorSprite(EnemyKind kind,bool civilian,const WorldActorMotion& actor)
{
    return SelectWorldActorSprite(kind,civilian,actor.Motion,actor.Facing,actor.Speed,actor.Social);
}
} // namespace Malediction
