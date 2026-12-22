#include "CombatAnimation.h"
#include <algorithm>
#include <cmath>

namespace Malediction
{
namespace
{
constexpr float Pi = 3.14159265358979323846f;
float Clamp(float x) { return std::max(0.f, std::min(1.f, x)); }
float Smooth(float x) { x=Clamp(x); return x*x*(3.f-2.f*x); }
float Span(float p,float a,float b) { return b>a ? Clamp((p-a)/(b-a)) : (p>=b?1.f:0.f); }
float Ease(float p,float a,float b) { return Smooth(Span(p,a,b)); }
float Bell(float p,float a,float b) { return std::sin(Pi*Span(p,a,b))*(p>=a&&p<=b?1.f:0.f); }
float Degrees(float x) { return x*Pi/180.f; }
CombatVertex Rotate(CombatVertex p,float cx,float cy,float angle,float weight)
{
    const float a=Degrees(angle)*weight, c=std::cos(a),s=std::sin(a);
    const float x=p.X-cx,y=p.Y-cy;
    return {cx+x*c-y*s,cy+x*s+y*c};
}
bool IsDrain(AnimationId id) { return id==AnimationId::LifeSiphon||id==AnimationId::GraveDrain; }
bool IsProjectile(AnimationId id,const CombatAnimationContext& c)
{
    return id==AnimationId::GuardStone||id==AnimationId::BossStone||id==AnimationId::BloodProjectile||id==AnimationId::SoulBolt||id==AnimationId::AcolyteHex
        || (c.Ranged&&(id==AnimationId::DaggerSlash||id==AnimationId::AxeChop||id==AnimationId::StaffStrike));
}
struct PoseKey { float At; int Cell; };
void PoseTrack(CombatMotion& m,float p,int idle,int windup,int strike,int follow,const CombatClip& clip)
{
    const PoseKey keys[]={{0,idle},{clip.AnticipationEnd*.48f,windup},
        {clip.Release,strike},{clip.Impact,follow},{clip.ImpactEnd,follow},
        {clip.RecoveryEnd,windup},{1,idle}};
    for(int i=0;i<6;++i)
    {
        if(p<=keys[i+1].At)
        {
            m.Cell=keys[i].Cell;m.NextCell=keys[i+1].Cell;
            // A short connected mesh transition, followed by a held readable pose.
            // Alpha crossfading is optional; renderers may choose the nearest key.
            const float transition=std::min(.065f,(keys[i+1].At-keys[i].At)*.48f);
            m.PoseBlend=Ease(p,keys[i+1].At-transition,keys[i+1].At);
            return;
        }
    }
    m.Cell=idle;m.NextCell=idle;m.PoseBlend=0;
}
}

const char* CombatPhaseName(CombatAnimationPhase phase)
{
    switch(phase)
    {
    case CombatAnimationPhase::Idle:return "idle";
    case CombatAnimationPhase::Anticipation:return "anticipation";
    case CombatAnimationPhase::Approach:return "approach";
    case CombatAnimationPhase::Strike:return "strike";
    case CombatAnimationPhase::Impact:return "impact";
    case CombatAnimationPhase::Recovery:return "recovery";
    case CombatAnimationPhase::Settle:return "settle";
    }
    return "idle";
}
int AnimationPresentedActor(const AnimationEvent& event)
{
    return event.Type==AnimationId::Hurt||event.Type==AnimationId::Bleed?event.Target:event.Actor;
}
bool AnimationDeathHasSettled(const std::vector<AnimationEvent>& events,int currentIndex,int actor,float health)
{
    if(!std::isfinite(health)||health>0)return false;
    if(currentIndex>=0)for(size_t i=static_cast<size_t>(currentIndex);i<events.size();++i)
        if(events[i].Type==AnimationId::Death&&AnimationPresentedActor(events[i])==actor)return false;
    return true;
}
bool IsAttackAnimation(AnimationId id)
{
    switch(id)
    {
    case AnimationId::DaggerSlash:case AnimationId::VampireBite:case AnimationId::BloodProjectile:
    case AnimationId::LifeSiphon:case AnimationId::AxeChop:case AnimationId::WolfScratch:
    case AnimationId::SavageBite:case AnimationId::RendingCleave:case AnimationId::SoulBolt:
    case AnimationId::StaffStrike:case AnimationId::GraveDrain:case AnimationId::SoulShackle:
    case AnimationId::NightsVerdict:case AnimationId::GuardBaton:case AnimationId::PrisonerShiv:
    case AnimationId::InfectedLunge:case AnimationId::UndeadClaw:case AnimationId::AcolyteHex:
    case AnimationId::BossFist:case AnimationId::BossSlam:case AnimationId::UnarmedStrike:case AnimationId::GuardStone:case AnimationId::BossStone:return true;
    default:return false;
    }
}
bool IsMeleeAnimation(AnimationId id,const CombatAnimationContext& context)
{
    return IsAttackAnimation(id)&&!IsProjectile(id,context)&&!IsDrain(id)
        &&id!=AnimationId::SoulShackle&&id!=AnimationId::NightsVerdict&&id!=AnimationId::BossSlam;
}
CombatClip GetCombatClip(AnimationId id,const CombatAnimationContext& context,bool reducedMotion)
{
    CombatClip c;
    switch(id)
    {
    case AnimationId::GuardStone:case AnimationId::BossStone:c={2.35f,.19f,.27f,.28f,.82f,.87f,.96f};break;
    case AnimationId::Dodge:case AnimationId::Miss:c={.58f,.1f,.2f,.21f,.55f,.65f,.90f};break;
    case AnimationId::DaggerSlash:c={1.32f,.19f,.38f,.40f,.56f,.65f,.91f};break;
    case AnimationId::VampireBite:c={1.48f,.22f,.43f,.44f,.58f,.68f,.91f};break;
    case AnimationId::BloodProjectile:c={1.48f,.21f,.33f,.34f,.65f,.73f,.91f};break;
    case AnimationId::LifeSiphon:c={1.82f,.22f,.30f,.31f,.61f,.72f,.91f};break;
    case AnimationId::AxeChop:c={1.58f,.26f,.42f,.43f,.57f,.66f,.92f};break;
    case AnimationId::WolfScratch:c={1.38f,.20f,.38f,.39f,.54f,.64f,.90f};break;
    case AnimationId::SavageBite:c={1.60f,.22f,.37f,.38f,.57f,.68f,.92f};break;
    case AnimationId::RendingCleave:c={1.76f,.27f,.41f,.42f,.56f,.67f,.92f};break;
    case AnimationId::SoulBolt:c={1.56f,.23f,.35f,.36f,.66f,.74f,.92f};break;
    case AnimationId::StaffStrike:c={1.48f,.23f,.42f,.43f,.56f,.65f,.91f};break;
    case AnimationId::GraveDrain:c={1.92f,.23f,.31f,.32f,.61f,.73f,.92f};break;
    case AnimationId::SoulShackle:c={1.78f,.25f,.36f,.37f,.64f,.73f,.92f};break;
    case AnimationId::NightsVerdict:c={2.28f,.28f,.38f,.39f,.65f,.75f,.93f};break;
    case AnimationId::GuardBaton:c={1.42f,.24f,.43f,.44f,.57f,.66f,.92f};break;
    case AnimationId::PrisonerShiv:c={1.24f,.19f,.40f,.41f,.55f,.64f,.90f};break;
    case AnimationId::InfectedLunge:c={1.48f,.23f,.36f,.37f,.56f,.66f,.92f};break;
    case AnimationId::UndeadClaw:c={1.54f,.27f,.41f,.42f,.58f,.67f,.92f};break;
    case AnimationId::AcolyteHex:c={1.72f,.25f,.35f,.36f,.65f,.74f,.92f};break;
    case AnimationId::BossFist:c={1.62f,.27f,.41f,.42f,.58f,.68f,.92f};break;
    case AnimationId::BossSlam:c={2.12f,.28f,.39f,.40f,.61f,.71f,.93f};break;
    case AnimationId::BossWindup:c={1.18f,.25f,.45f,.45f,.62f,.74f,.93f};break;
    case AnimationId::BossEnrage:c={1.30f,.23f,.41f,.42f,.57f,.70f,.92f};break;
    case AnimationId::Defend:c={.78f,.21f,.37f,.38f,.53f,.67f,.90f};break;
    case AnimationId::Drink:c={1.06f,.20f,.35f,.36f,.55f,.70f,.91f};break;
    case AnimationId::Flee:c={.94f,.16f,.30f,.31f,.53f,.64f,.89f};break;
    case AnimationId::Hurt:case AnimationId::Bleed:c={.64f,.05f,.12f,.13f,.20f,.40f,.80f};break;
    case AnimationId::Heal:case AnimationId::Resource:c={.22f,.05f,.12f,.13f,.20f,.40f,.80f};break;
    case AnimationId::Stunned:c={.50f,.16f,.29f,.30f,.46f,.64f,.89f};break;
    case AnimationId::Death:c={1.40f,.17f,.29f,.30f,.48f,.65f,.92f};break;
    case AnimationId::Victory:c={1.10f,.20f,.38f,.39f,.55f,.70f,.92f};break;
    case AnimationId::LevelUp:c={1.35f,.20f,.38f,.39f,.55f,.70f,.92f};break;
    case AnimationId::UnarmedStrike:
        c=context.Class==ClassId::Vampire?CombatClip{1.14f,.19f,.39f,.40f,.55f,.65f,.90f}:
            context.Class==ClassId::Werewolf?CombatClip{1.34f,.25f,.41f,.42f,.57f,.67f,.92f}:
            CombatClip{1.24f,.23f,.42f,.43f,.56f,.66f,.91f};break;
    }
    if(IsProjectile(id,context)&&context.Ranged)
        c={1.46f,.23f,.35f,.36f,.66f,.74f,.92f};
    // Melee keeps a legible physical approach/contact on its shorter clock.
    // The narrowest .09 normalized contact hold remains at least100ms.
    // Timed reactions use this clock for input. Accessibility must not shrink
    // a normal 1.269s stone flight into a 0.173s flight/41ms response window.
    const bool IncomingReaction=!context.Player&&(id==AnimationId::GuardStone||id==AnimationId::BossStone||id==AnimationId::AcolyteHex);
    if(reducedMotion&&!IncomingReaction) {
        const bool HeldRanged=context.Player&&context.Ranged&&
            (id==AnimationId::DaggerSlash||id==AnimationId::AxeChop||id==AnimationId::StaffStrike);
        const float Limit=IsMeleeAnimation(id,context)?1.12f:id==AnimationId::Drink?.90f:HeldRanged?1.f:.32f;
        c.Duration=std::min(Limit,c.Duration);
    }
    return c;
}

CombatMotion SampleCombatIdle(const CombatAnimationContext& context,float seconds,float actorPhase,bool reducedMotion)
{
    CombatMotion m;
    m.Rig.Facing=context.Player?1.f:-1.f;
    if(reducedMotion)return m;
    const float rate=context.Player?(context.Class==ClassId::Werewolf?1.78f:1.42f)
        :(context.Kind==EnemyKind::Boss?1.05f:1.54f);
    const float t=seconds*rate+actorPhase;
    m.Rig.Breath=std::sin(t)*.0042f;
    m.Rig.TorsoBend=std::sin(t)*.65f;
    m.Rig.HeadTilt=std::sin(t*.72f+.65f)*.85f;
    m.Rig.ArmSwing=std::sin(t-.4f)*1.1f;
    m.Rig.ForearmSwing=std::sin(t-.72f)*.7f;
    m.Rig.WeaponLag=std::sin(t-.95f)*.8f;
    m.Rig.HipShift=std::sin(t*.54f)*.0024f;
    return m;
}

const char* SocialActionName(SocialAction action)
{
    switch(action) {
    case SocialAction::Idle:return "idle";case SocialAction::Talk:return "talk";
    case SocialAction::DealCards:return "deal_cards";case SocialAction::Laugh:return "laugh";
    case SocialAction::Drink:return "drink";case SocialAction::Pray:return "pray";
    }
    return "idle";
}
CombatMotion SampleLocomotion(const CombatAnimationContext& context,float seconds,float speed01,
                             int facing,float actorPhase,bool reducedMotion)
{
    CombatMotion m=SampleCombatIdle(context,seconds,actorPhase,reducedMotion);
    facing=std::max(0,std::min(3,facing));
    const float speed=Clamp(speed01);
    m.Cell=m.NextCell=context.Player?facing:0;
    // Mirroring happens before mesh deformation, including stopped idle poses.
    if(!context.Player&&facing==1)m.Rig.Facing=1;
    if(speed<.001f)return m;
    const float cadence=context.Player?(context.Class==ClassId::Vampire?1.34f:context.Class==ClassId::Werewolf?1.08f:1.02f)
        :context.Kind==EnemyKind::Boss?.66f:context.Kind==EnemyKind::Undead?.79f:
         context.Kind==EnemyKind::Infected?1.31f:context.Kind==EnemyKind::Acolyte?.93f:
         context.Kind==EnemyKind::Prisoner?1.19f:1.10f;
    // Speed scales stride amplitude, never the absolute clock: multiplying
    // elapsed time by a changing speed would snap foot phase on acceleration.
    const float phase=seconds*cadence*2*Pi+actorPhase;
    const float step=std::sin(phase),opposite=-step;
    const float strength=speed*(reducedMotion?.58f:1.f);
    const bool side=facing==1||facing==3;
    const float direction=facing==3?-1.f:1.f;
    const float hipAngle=side?18.f:8.f;
    m.Rig.WalkWeight=strength;
    m.Rig.WalkDepth=side?0.f:facing==0?-1.f:1.f;
    m.Rig.LeftHip=step*hipAngle*direction;
    m.Rig.RightHip=opposite*hipAngle*direction;
    m.Rig.LeftKnee=std::max(0.f,step)*19.f*direction;
    m.Rig.RightKnee=std::max(0.f,opposite)*19.f*direction;
    m.Rig.LeftFootLift=std::max(0.f,step)*.045f;
    m.Rig.RightFootLift=std::max(0.f,opposite)*.045f;
    m.Rig.LeftFootSlide=step*(side?.040f:.013f)*direction;
    m.Rig.RightFootSlide=opposite*(side?.040f:.013f)*direction;
    m.Rig.ArmSwing=step*11.f*strength;
    m.Rig.RearArmSwing=-step*12.f*strength;
    m.Rig.ForearmSwing=-step*4.f*strength;
    m.Rig.TorsoBend=step*1.35f*strength;
    m.Rig.HeadTilt=-step*.85f*strength;
    m.Rig.HipShift=std::sin(phase*2)*.006f*strength;
    m.Rig.ClothSway=std::sin(phase-.6f)*.012f*strength;
    m.Rig.Breath=0;
    m.LocalY=(1-std::cos(phase*2))*.004f*strength;
    if(context.Player) {
        // The approved sheets supply genuine directional standing/stepping
        // keys. Gait joints add the opposite stride, knee flex and arm follow.
        m.Cell=step>=0?facing+4:facing;
        m.NextCell=step>=0?facing:facing+4;
        m.PoseBlend=0;
    }
    return m;
}
CombatMotion SampleSocialMotion(const CombatAnimationContext& context,SocialAction action,
                               float seconds,float actorPhase,bool reducedMotion,bool mirrored)
{
    CombatMotion m=SampleCombatIdle(context,seconds,actorPhase,reducedMotion);
    const float scale=reducedMotion?.35f:1.f;
    const float t=seconds+actorPhase;
    const float p=t-std::floor(t/4.f)*4.f;
    const float gesture=Ease(p,0,.65f)*(1-Ease(p,2.7f,3.7f));
    const float facing=m.Rig.Facing;
    switch(action) {
    case SocialAction::Talk:
        m.Rig.HeadTilt+=std::sin(t*3.1f)*2.5f*scale;
        m.Rig.RearArmSwing=std::sin(t*2.f)*5.f*scale;
        m.Rig.HandReachX=facing*.035f*std::sin(t*2.f)*scale;
        m.Rig.HandReachY=(.025f+.015f*std::sin(t*2.7f))*scale;break;
    case SocialAction::DealCards: {
        const float deal=(std::sin(t*2.6f)+1)*.5f;
        m.Rig.TorsoBend=facing*(3.f+deal*2.f)*scale;
        m.Rig.HeadTilt=facing*4.f*scale;
        m.Rig.HandReachX=-facing*(.10f+.13f*deal)*scale;
        m.Rig.HandReachY=(-.025f-.025f*deal)*scale;
        m.Rig.RearArmSwing=std::sin(t*2.6f-.6f)*3.f*scale;break;
    }
    case SocialAction::Laugh:
        m.Rig.TorsoBend=std::sin(t*9.f)*2.8f*scale;
        m.Rig.HeadTilt=-facing*(4.f+std::sin(t*9.f)*3.f)*scale;
        m.Rig.Breath=(.007f+.004f*std::sin(t*9.f))*scale;
        m.Rig.ArmSwing=std::sin(t*9.f-.4f)*3.f*scale;
        m.Rig.RearArmSwing=-std::sin(t*9.f+.2f)*3.f*scale;break;
    case SocialAction::Drink:
        m.Rig.HandReachX=facing*.30f*gesture*scale;
        m.Rig.HandReachY=.39f*gesture*scale;
        m.Rig.HeadTilt=-facing*(5.f+std::sin(t*4.f)*1.5f)*gesture*scale;
        m.Rig.TorsoBend=facing*2.f*gesture*scale;
        m.Rig.RearArmSwing=3.f*gesture*scale;break;
    case SocialAction::Pray:
        m.Rig.HandReachX=facing*.18f*scale;
        m.Rig.HandReachY=(.08f+.006f*std::sin(t*1.3f))*scale;
        m.Rig.HeadTilt=facing*7.f*scale;m.Rig.TorsoBend=-facing*2.f*scale;
        m.Rig.ClothSway=std::sin(t*.9f)*.004f*scale;break;
    case SocialAction::Idle:break;
    }
    if(mirrored) {
        // The renderer reflects source X before mesh articulation. Reflect
        // every asymmetric social transform too, not only the wrist offset.
        m.Rig.Facing=-m.Rig.Facing;
        m.Rig.Lean=-m.Rig.Lean;m.Rig.TorsoBend=-m.Rig.TorsoBend;
        m.Rig.HeadTilt=-m.Rig.HeadTilt;m.Rig.ArmSwing=-m.Rig.ArmSwing;
        m.Rig.ForearmSwing=-m.Rig.ForearmSwing;m.Rig.WeaponLag=-m.Rig.WeaponLag;
        m.Rig.RearArmSwing=-m.Rig.RearArmSwing;
        m.Rig.HipShift=-m.Rig.HipShift;m.Rig.ClothSway=-m.Rig.ClothSway;
        m.Rig.HandReachX=-m.Rig.HandReachX;m.LocalX=-m.LocalX;
    }
    return m;
}

CombatVertex SampleSocialHand(const CombatAnimationContext& context,const CombatRig& rig,bool freeHand,bool mirrored,float widthScale)
{
    // Guard idle0: source hand242,271 / anchor148,370 / reference254.
    // The opposite painted hand is74,271. Other roles use their body-relative
    // wrist positions; guard cards/rum are the props that need exact attachment.
    float x=freeHand?.3701f:-.2913f,y=.3898f;
    if(context.Player){x=freeHand?-.24f:.27f;y=.49f;}
    else if(context.Kind==EnemyKind::Boss){x=freeHand?.30f:-.28f;y=.38f;}
    else if(context.Kind==EnemyKind::Acolyte){x=freeHand?.19f:-.22f;y=.42f;}
    else if(context.Kind==EnemyKind::Infected){x=freeHand?.12f:-.20f;y=.40f;}
    // RigAtlas mirrors/scales the source coordinates before articulation.
    // Mirroring an already deformed result moves the hand onto another joint.
    return DeformCombatVertex(rig,x*widthScale*(mirrored?-1.f:1.f),y);
}

CombatMotion SampleCombatAnimation(AnimationId id,const CombatAnimationContext& context,float elapsed,bool reducedMotion)
{
    const CombatClip c=GetCombatClip(id,context,reducedMotion);
    const float p=Clamp(elapsed/c.Duration);
    CombatMotion m;
    m.Rig.Facing=context.Player?1.f:-1.f;
    m.Phase=p<c.AnticipationEnd?CombatAnimationPhase::Anticipation:
        p<c.ApproachEnd?CombatAnimationPhase::Approach:p<c.Impact?CombatAnimationPhase::Strike:
        p<c.ImpactEnd?CombatAnimationPhase::Impact:p<c.RecoveryEnd?CombatAnimationPhase::Recovery:
        p<1?CombatAnimationPhase::Settle:CombatAnimationPhase::Idle;
    const float wind=Ease(p,0,c.AnticipationEnd)*(1-Ease(p,c.Release,c.Impact));
    const float strike=Ease(p,c.Release,c.Impact);
    const float recover=1-Ease(p,c.ImpactEnd,c.RecoveryEnd);
    const float contact=Bell(p,c.Release,c.ImpactEnd);
    const float settle=Bell(p,c.RecoveryEnd,1);
    const float follow=strike*recover;
    const float approach=Ease(p,c.AnticipationEnd,c.ApproachEnd);
    const float returnHome=1-Ease(p,c.ImpactEnd,c.RecoveryEnd);
    const float attackWeight=IsAttackAnimation(id)?1.f:0.f;
    m.Travel=IsMeleeAnimation(id,context)?approach*returnHome:0.f;
    m.LocalX=(-.027f*wind+.018f*follow)*attackWeight;
    m.LocalY=-.012f*wind*attackWeight;
    m.Rig.Lean=-3.f*wind+6.f*follow;
    m.Rig.TorsoBend=-4.f*wind+7.f*follow;
    m.Rig.HeadTilt=2.f*wind-3.f*follow;
    m.Rig.ArmSwing=-10.f*wind+16.f*follow;
    m.Rig.ForearmSwing=-8.f*wind+12.f*follow;
    m.Rig.WeaponLag=-7.f*wind+9.f*Bell(p,c.Release,c.ImpactEnd);
    m.Rig.HipShift=-.012f*wind+.014f*follow;
    m.Rig.Stride=std::sin(approach*Pi*2.f)*.025f*returnHome;
    m.Rig.Breath=settle*.002f;
    if(p>=c.Release&&p<=c.ImpactEnd)
    {
        m.EffectProgress=Span(p,c.Release,c.Impact);
        m.EffectWeight=Ease(p,c.Release,c.Release+.045f)*(1-Ease(p,c.Impact,c.ImpactEnd));
    }
    const float impactAge=p-c.Impact;
    if(impactAge>=0)
    {
        m.ImpactPulse=std::exp(-impactAge*32.f)*(1-Ease(p,c.ImpactEnd,c.RecoveryEnd));
        m.TargetRecoil=std::sin(std::min(1.f,impactAge/.115f)*Pi*.5f)*std::exp(-impactAge*8.f)
            *(1-Ease(p,c.ImpactEnd,c.RecoveryEnd));
        m.CameraImpulse=m.ImpactPulse;
    }
    int windCell=context.Player?8:1,strikeCell=context.Player?9:1,followCell=context.Player?10:1;
    switch(id)
    {
    case AnimationId::DaggerSlash:
        m.Rig.Lean=-5.f*wind+11.f*follow;m.Rig.ArmSwing=-16.f*wind+23.f*follow;
        m.Rig.ForearmSwing=-12.f*wind+15.f*follow;m.Rig.HipShift=-.017f*wind+.025f*follow;break;
    case AnimationId::UnarmedStrike:
        // These painted key poses already extend the punching arm. Large
        // additive weapon-style follow-through angles folded the fist back
        // down toward the hip; retain the coil, then use restrained contact
        // articulation so the knuckles remain in front of the opponent.
        if(context.Class==ClassId::Werewolf)
        {
            m.Rig.Lean=-7.f*wind+6.f*follow;m.Rig.TorsoBend=-6.f*wind+5.f*follow;
            m.Rig.ArmSwing=-20.f*wind+10.f*follow;m.Rig.ForearmSwing=-13.f*wind+8.f*follow;
            m.LocalY=-.010f*contact;
        }
        else if(context.Class==ClassId::Necromancer)
        {
            m.Rig.Lean=-3.f*wind+3.f*follow;m.Rig.TorsoBend=-3.f*wind+3.f*follow;
            m.Rig.ArmSwing=-8.f*wind+5.f*follow;m.Rig.ForearmSwing=-9.f*wind+6.f*follow;
            m.Rig.HeadTilt=3.f*wind-3.f*follow;
        }
        else
        {
            m.Rig.Lean=-4.f*wind+5.f*follow;m.Rig.TorsoBend=-4.f*wind+4.f*follow;
            m.Rig.ArmSwing=-12.f*wind+7.f*follow;m.Rig.ForearmSwing=-15.f*wind+8.f*follow;
            m.Rig.HipShift=-.012f*wind+.012f*follow;
        }
        m.Rig.WeaponLag=0;break;
    case AnimationId::VampireBite:
        windCell=8;strikeCell=10;followCell=10;m.LocalY=-.035f*contact;
        m.Rig.TorsoBend=-5.f*wind+12.f*follow;m.Rig.HeadTilt=-9.f*contact;
        m.Rig.ArmSwing=10.f*wind+9.f*follow;m.Rig.ForearmSwing=11.f*follow;break;
    case AnimationId::AxeChop:
        m.Rig.ArmSwing=-22.f*wind+27.f*follow;m.Rig.ForearmSwing=-17.f*wind+19.f*follow;
        m.Rig.TorsoBend=-7.f*wind+13.f*follow;m.Rig.WeaponLag=-12.f*wind+15.f*contact;
        m.LocalY=-.023f*contact;break;
    case AnimationId::WolfScratch:
        strikeCell=10;followCell=10;m.Rig.Lean=12.f*follow-5.f*wind;
        m.Rig.ArmSwing=-20.f*wind+28.f*follow;m.Rig.ForearmSwing=21.f*follow;
        m.LocalY=.045f*Bell(p,c.AnticipationEnd,c.Impact);break;
    case AnimationId::SavageBite:
        windCell=12;strikeCell=13;followCell=13;
        m.LocalY=-.042f*wind+.14f*Bell(p,c.AnticipationEnd,c.Impact);
        m.Rig.Lean=-7.f*wind+16.f*follow;m.Rig.TorsoBend=9.f*wind+7.f*follow;
        m.Rig.HeadTilt=-10.f*contact;m.Rig.Stride=.044f*contact;break;
    case AnimationId::RendingCleave:
        m.Rig.ArmSwing=-26.f*wind+32.f*follow;m.Rig.ForearmSwing=-17.f*wind+25.f*follow;
        m.Rig.TorsoBend=-10.f*wind+16.f*follow;m.Rig.Lean=-7.f*wind+10.f*follow;
        m.Rig.HipShift=-.03f*wind+.036f*follow;m.Rig.WeaponLag=-13.f*wind+18.f*contact;break;
    case AnimationId::StaffStrike:
        strikeCell=10;followCell=10;m.Rig.ArmSwing=-14.f*wind+24.f*follow;
        m.Rig.ForearmSwing=-11.f*wind+20.f*follow;m.Rig.WeaponLag=-9.f*wind+15.f*contact;
        m.Rig.TorsoBend=-6.f*wind+10.f*follow;break;
    case AnimationId::BloodProjectile:case AnimationId::SoulBolt:case AnimationId::AcolyteHex:
        windCell=context.Player?12:1;strikeCell=context.Player?13:1;followCell=strikeCell;
        m.Rig.ArmSwing=-13.f*wind+17.f*follow;m.Rig.ForearmSwing=-12.f*wind+20.f*follow;
        m.Rig.Lean=-4.f*wind-5.f*Bell(p,c.Release,c.Impact);
        m.Rig.HeadTilt=3.f*wind+2.f*follow;m.LocalX=-.018f*contact;m.LocalY=.008f*wind;break;
    case AnimationId::LifeSiphon:case AnimationId::GraveDrain:
        windCell=12;strikeCell=13;followCell=12;
        m.Rig.ArmSwing=-12.f*wind+12.f*follow;m.Rig.ForearmSwing=-14.f*wind+17.f*follow;
        m.Rig.HeadTilt=-5.f*follow;m.Rig.TorsoBend=-4.f*wind-3.f*follow;
        m.LocalY=.018f*contact;m.EffectWeight=Bell(p,c.Release,c.RecoveryEnd);
        m.EffectProgress=Span(p,c.Release,c.RecoveryEnd);break;
    case AnimationId::SoulShackle:
        windCell=12;strikeCell=13;followCell=13;m.LocalY=.030f*contact;
        m.Rig.ArmSwing=-17.f*wind+24.f*follow;m.Rig.ForearmSwing=15.f*follow;
        m.Rig.TorsoBend=-5.f*follow;m.Rig.HeadTilt=-5.f*follow;break;
    case AnimationId::NightsVerdict:
        windCell=12;strikeCell=13;followCell=12;m.LocalY=.10f*Bell(p,c.AnticipationEnd,c.RecoveryEnd);
        m.Rig.ArmSwing=-22.f*wind+25.f*follow;m.Rig.ForearmSwing=-16.f*wind+21.f*follow;
        m.Rig.TorsoBend=-8.f*wind-5.f*follow;m.Rig.HeadTilt=-8.f*follow;
        m.CameraImpulse*=1.7f;break;
    case AnimationId::GuardBaton:
        m.Rig.ArmSwing=-19.f*wind+25.f*follow;m.Rig.WeaponLag=-11.f*wind+16.f*contact;
        m.Rig.TorsoBend=-6.f*wind+10.f*follow;break;
    case AnimationId::PrisonerShiv:
        m.Rig.ArmSwing=-11.f*wind+21.f*follow;m.Rig.ForearmSwing=-16.f*wind+23.f*follow;
        m.Rig.Lean=-6.f*wind+13.f*follow;m.LocalY=-.018f*contact;break;
    case AnimationId::InfectedLunge:
        m.LocalY=-.03f*wind+.09f*Bell(p,c.AnticipationEnd,c.Impact);
        m.Rig.Lean=-8.f*wind+17.f*follow;m.Rig.HeadTilt=-10.f*contact;
        m.Rig.ArmSwing=-13.f*wind+19.f*follow;break;
    case AnimationId::UndeadClaw:
        m.Rig.TorsoBend=6.f*wind+11.f*follow;m.Rig.ArmSwing=-18.f*wind+24.f*follow;
        m.Rig.ForearmSwing=17.f*follow;m.Rig.HeadTilt=6.f*wind-7.f*follow;break;
    case AnimationId::BossFist:
        m.Rig.Lean=-7.f*wind+13.f*follow;m.Rig.ArmSwing=-23.f*wind+29.f*follow;
        m.Rig.ForearmSwing=-15.f*wind+25.f*follow;m.Rig.TorsoBend=-8.f*wind+12.f*follow;
        m.CameraImpulse*=1.4f;break;
    case AnimationId::BossSlam:
        m.LocalY=-.045f*wind+.025f*Bell(p,c.AnticipationEnd,c.Impact);
        m.Rig.ArmSwing=-25.f*wind+28.f*follow;m.Rig.ForearmSwing=-16.f*wind+20.f*follow;
        m.Rig.TorsoBend=-12.f*wind+17.f*follow;m.Rig.Lean=-7.f*wind+8.f*follow;
        m.CameraImpulse*=2.f;break;
    case AnimationId::BossWindup:case AnimationId::BossEnrage:
        windCell=strikeCell=followCell=1;m.Rig.ArmSwing=-22.f*Bell(p,0,1);
        m.Rig.HeadTilt=-8.f*Bell(p,0,1);m.Rig.TorsoBend=-7.f*Bell(p,0,1);
        m.LocalY=(id==AnimationId::BossEnrage?.035f:-.025f)*Bell(p,0,1);break;
    case AnimationId::Defend:
        windCell=strikeCell=followCell=8;m.Rig.TorsoBend=6.f*Bell(p,0,1);
        m.Rig.ArmSwing=-12.f*Bell(p,0,1);m.LocalY=-.018f*Bell(p,0,1);break;
    case AnimationId::Drink:
        windCell=strikeCell=followCell=14;m.Rig.ArmSwing=-17.f*Bell(p,.08f,.84f);
        m.Rig.ForearmSwing=-22.f*Bell(p,.18f,.80f);m.Rig.HeadTilt=-7.f*Bell(p,.23f,.73f);
        m.LocalY=-.016f*wind;break;
    case AnimationId::Flee:
        windCell=7;strikeCell=5;followCell=7;m.Travel=-Ease(p,.12f,1);
        m.Rig.Lean=-12.f*Ease(p,0,.30f);m.Rig.Stride=std::sin(p*Pi*8)*.025f;
        m.LocalY=std::fabs(std::sin(p*Pi*8))*.014f;break;
    case AnimationId::Hurt:case AnimationId::Bleed:
        windCell=strikeCell=followCell=context.Player?11:2;
        m.TargetRecoil=Bell(p,0,1)*.35f;m.Rig.Lean=-7.f*Bell(p,0,1);
        m.Rig.HeadTilt=6.f*Bell(p,0,1);m.Rig.ArmSwing=5.f*Bell(p,0,1);break;
    case AnimationId::Stunned:
        windCell=strikeCell=followCell=context.Player?11:2;
        m.Rig.HeadTilt=std::sin(p*Pi*4)*4.f*Bell(p,0,1);m.LocalY=-.012f*Bell(p,0,1);break;
    case AnimationId::Death:
        windCell=context.Player?11:2;strikeCell=followCell=context.Player?15:3;
        m.Rig.Lean=-7.f*Bell(p,0,1);m.Rig.HeadTilt=9.f*Bell(p,0,1);
        m.Rig.ArmSwing=12.f*Bell(p,0,1);break;
    default:windCell=strikeCell=followCell=0;break;
    }
    if(IsProjectile(id,context)&&context.Ranged)
    {
        windCell=12;strikeCell=followCell=13;m.Travel=0;m.LocalY=0;
        m.Rig.ArmSwing=-14.f*wind+20.f*follow;m.Rig.ForearmSwing=17.f*follow;
        m.Rig.Lean=-5.f*wind-4.f*contact;
    }
    // In Y-up coordinates positive angles turn toward -X. The player attacks
    // toward +X; the original enemy artwork attacks toward -X.
    if(context.Player)
    {
        m.Rig.Lean=-m.Rig.Lean;m.Rig.TorsoBend=-m.Rig.TorsoBend;
        m.Rig.HeadTilt=-m.Rig.HeadTilt;m.Rig.ArmSwing=-m.Rig.ArmSwing;
        m.Rig.ForearmSwing=-m.Rig.ForearmSwing;m.Rig.WeaponLag=-m.Rig.WeaponLag;
    }
    else {m.LocalX=-m.LocalX;m.Rig.HipShift=-m.Rig.HipShift;}
    CombatClip poseClip=c;
    // Fist pose9 contains the extended knuckles. Keep that painted contact
    // through the complete impact window; pose10 begins only with recovery.
    if(id==AnimationId::UnarmedStrike)poseClip.Impact=c.ImpactEnd;
    PoseTrack(m,p,0,windCell,strikeCell,followCell,poseClip);
    if(id==AnimationId::GuardStone||id==AnimationId::BossStone||id==AnimationId::Dodge||id==AnimationId::Miss) {
        m.Rig=CombatRig{};m.Cell=m.NextCell=0;m.PoseBlend=0;m.LocalX=m.LocalY=0;m.Travel=0;
    }
    if(id==AnimationId::Death&&p>=c.Impact) {m.Cell=followCell;m.NextCell=followCell;m.PoseBlend=0;}
    if(p>=1&&id!=AnimationId::Death)
    {
        m=CombatMotion{}; // Exact rest anchor at both endpoints; no accumulated drift.
    }
    if(reducedMotion)
    {
        m.Travel=0;m.LocalX=0;m.LocalY=0;m.Rig=CombatRig{};
        m.CameraImpulse=0;m.TargetRecoil*=.2f;
    }
    return m;
}

CombatVertex DeformCombatVertex(const CombatRig& rig,float x,float y)
{
    CombatVertex p{x,y};
    const float aboveFeet=Smooth(Span(y,.055f,.37f));
    const float torso=Smooth(Span(y,.40f,.78f));
    const float head=Smooth(Span(y,.83f,.96f));
    p.X+=rig.HipShift*aboveFeet;
    p=Rotate(p,0,.04f,rig.Lean,aboveFeet);
    p=Rotate(p,0,.43f,rig.TorsoBend,torso);
    p=Rotate(p,0,.87f,rig.HeadTilt,head);
    // The arm/weapon side is smoothly weighted outside the torso. This preserves
    // anatomy without cutting an opaque body into independently sliding strips.
    const float armSide=Smooth(Span(x*rig.Facing,.075f,.26f));
    const float armHeight=Smooth(Span(y,.35f,.52f))*(1-Smooth(Span(y,.86f,.98f)));
    const float arm=armSide*armHeight;
    p=Rotate(p,.075f*rig.Facing,.72f,rig.ArmSwing,arm);
    const float forearm=Smooth(Span(x*rig.Facing,.18f,.38f))*armHeight;
    p=Rotate(p,.22f*rig.Facing,.57f,rig.ForearmSwing,forearm);
    const float weapon=Smooth(Span(x*rig.Facing,.28f,.52f))*Smooth(Span(y,.28f,.53f));
    p=Rotate(p,.24f*rig.Facing,.58f,rig.WeaponLag,weapon);
    const float rearSide=Smooth(Span(-x*rig.Facing,.075f,.26f));
    p=Rotate(p,-.075f*rig.Facing,.72f,rig.RearArmSwing,rearSide*armHeight);
    const float wristHeight=Smooth(Span(y,.22f,.38f))*(1-Smooth(Span(y,.69f,.79f)));
    const float freeReach=Smooth(Span(-x*rig.Facing,.10f,.25f))*wristHeight;
    p.X+=rig.HandReachX*freeReach;p.Y+=rig.HandReachY*freeReach;
    p.Y+=rig.Breath*torso;
    // Alternating foot lift dies out at the planted anchor and at the waist.
    const float legs=Smooth(Span(y,.02f,.15f))*(1-Smooth(Span(y,.33f,.48f)));
    p.X+=rig.Stride*legs*(x<0?-1.f:1.f)*.45f;
    p.Y+=std::max(0.f,rig.Stride*(x<0?-1.f:1.f))*legs*.42f;
    if(rig.WalkWeight>0) {
        const float left=1-Smooth(Span(x,-.035f,.035f)),right=1-left;
        const float lower=1-Smooth(Span(y,.36f,.50f));
        const float knee=1-Smooth(Span(y,.16f,.29f));
        CombatVertex leftLeg=Rotate(p,-.085f,.43f,rig.LeftHip,lower);
        leftLeg=Rotate(leftLeg,-.09f,.22f,rig.LeftKnee,knee);
        CombatVertex rightLeg=Rotate(p,.085f,.43f,rig.RightHip,lower);
        rightLeg=Rotate(rightLeg,.09f,.22f,rig.RightKnee,knee);
        const float feet=1-Smooth(Span(y,.08f,.29f));
        const float lift=(rig.LeftFootLift*left+rig.RightFootLift*right)*feet;
        const float slide=(rig.LeftFootSlide*left+rig.RightFootSlide*right)*feet;
        const float gaitX=leftLeg.X*left+rightLeg.X*right;
        const float gaitY=leftLeg.Y*left+rightLeg.Y*right;
        p.X+=(gaitX-p.X+slide)*rig.WalkWeight;
        p.Y+=(gaitY-p.Y+lift+slide*rig.WalkDepth)*rig.WalkWeight;
    }
    const float cloth=Smooth(Span(std::fabs(x),.12f,.26f))*Smooth(Span(y,.03f,.14f))
        *(1-Smooth(Span(y,.48f,.60f)));
    p.X+=rig.ClothSway*cloth;
    return p;
}
}
