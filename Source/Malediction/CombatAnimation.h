#pragma once

// Presentation only: no damage, turn, resource, or character-size rules live here.
// Coordinates use the original sprite foot anchor and its reference body height.
#include "CombatModel.h"

namespace Malediction
{
enum class CombatAnimationPhase { Idle, Anticipation, Approach, Strike, Impact, Recovery, Settle };
const char* CombatPhaseName(CombatAnimationPhase phase);

struct CombatAnimationContext
{
    ClassId Class = ClassId::Vampire;
    EnemyKind Kind = EnemyKind::Guard;
    bool Player = true;
    bool Ranged = false;
};

struct CombatClip
{
    float Duration = 1;
    // Normalized points on this clip. ImpactEnd creates a readable contact hold.
    float AnticipationEnd = .20f;
    float ApproachEnd = .40f;
    float Release = .40f;
    float Impact = .56f;
    float ImpactEnd = .64f;
    float RecoveryEnd = .91f;
};

struct CombatRig
{
    // Angles in degrees, other values in units of reference body height.
    float Facing = 1; // Arm/weapon side in original art: player +X, enemies -X.
    float Lean = 0;
    float TorsoBend = 0;
    float HeadTilt = 0;
    float ArmSwing = 0;
    float ForearmSwing = 0;
    float WeaponLag = 0;
    float HipShift = 0;
    float Stride = 0;
    float Breath = 0;
    // Locomotion joints are independent of attack articulation. Default zero
    // preserves the planted combat feet and every existing contact anchor.
    float WalkWeight = 0;
    float LeftHip = 0, RightHip = 0;
    float LeftKnee = 0, RightKnee = 0;
    float LeftFootLift = 0, RightFootLift = 0;
    float LeftFootSlide = 0, RightFootSlide = 0;
    float WalkDepth = 0;
    float RearArmSwing = 0;
    float ClothSway = 0;
    // A smooth elbow/wrist reach on the free-hand side, used for cards/rum.
    float HandReachX = 0, HandReachY = 0;
};

struct CombatVertex { float X = 0; float Y = 0; };
struct CombatMotion
{
    CombatAnimationPhase Phase = CombatAnimationPhase::Idle;
    int Cell = 0;
    int NextCell = 0;
    float PoseBlend = 0;
    // 0 = original foot position, 1 = contact position. Renderer determines reach
    // from the actor/target distance, so a melee attack actually reaches its foe.
    float Travel = 0;
    float LocalX = 0;
    float LocalY = 0;
    CombatRig Rig;
    float TargetRecoil = 0;
    float EffectProgress = 0;
    float EffectWeight = 0;
    float ImpactPulse = 0;
    float CameraImpulse = 0;
};

bool IsAttackAnimation(AnimationId id);
// Hurt and bleed events retain their damage source in Actor; the painted
// reaction belongs to Target. Other events present their Actor directly.
int AnimationPresentedActor(const AnimationEvent& event);
// A living actor and a pending/active Death retain their current pose. A dead
// actor with no remaining Death event holds its final pose across later turns.
bool AnimationDeathHasSettled(const std::vector<AnimationEvent>& events,int currentIndex,int actor,float displayedHealth);
bool IsMeleeAnimation(AnimationId id, const CombatAnimationContext& context);
CombatClip GetCombatClip(AnimationId id, const CombatAnimationContext& context = {},
                         bool reducedMotion = false);
CombatMotion SampleCombatAnimation(AnimationId id, const CombatAnimationContext& context,
                                   float elapsedSeconds, bool reducedMotion = false);
CombatMotion SampleCombatIdle(const CombatAnimationContext& context, float elapsedSeconds,
                              float actorPhase = 0, bool reducedMotion = false);
enum class SocialAction { Idle, Talk, DealCards, Laugh, Drink, Pray };
const char* SocialActionName(SocialAction action);
// Speed is normalized0..1. Facing:0south/front,1east,2north/back,3west.
// Player sheets have genuine directional walk keys. SelectWorldActorSprite
// maps NPC locomotion to dedicated four-view Idle/WalkABC painted sheets,
// reducing residual joint amplitudes to avoid a doubled stride. Original
// four-state NPC sheets remain for combat reactions and social attachments.
CombatMotion SampleLocomotion(const CombatAnimationContext& context,float elapsedSeconds,
                             float speed01,int facing,float actorPhase=0,
                             bool reducedMotion=false);
CombatMotion SampleSocialMotion(const CombatAnimationContext& context,SocialAction action,
                               float elapsedSeconds,float actorPhase=0,
                               bool reducedMotion=false,bool mirrored=false);
// Actual painted hand attachment, in the same foot-relative units as the mesh.
CombatVertex SampleSocialHand(const CombatAnimationContext& context,const CombatRig& rig,
                             bool freeHand=true,bool mirrored=false,float widthScale=1);
// Input and output X/Y are foot-relative body-height units, with Y pointing up.
// Mesh vertices retain original UVs; only geometry changes. Feet stay planted
// during combat; a nonzero WalkWeight explicitly enables their gait joints.
CombatVertex DeformCombatVertex(const CombatRig& rig, float x, float y);
}
