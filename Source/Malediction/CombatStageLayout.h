#pragma once
// Presentation-only shared combat geometry, material contact and camera scale.
#include "CombatAnimation.h"
#include "CombatBlood.h"
#include "AtlasLayout.h"
#include "AppearanceBodyLayout.h"
#include "AppearanceLayout.h"
#include <algorithm>
#include <cmath>

namespace Malediction {
struct StagePoint { float X=0,Y=0; };
struct CombatStageLayout {
    bool BossArena=false;
    float FloorY=479,HumanScale=1,PlayerRawHeight=300,OrdinaryHeight=265,BossHeight=385;
    float PlayerX=290,SingleEnemyX=940,SplitEnemyX=825,EnemySpacing=250;
};
struct CombatStageActor {
    StagePoint Foot;
    float Height=300,MotionHeight=300,GeometryScale=1;
    CombatAnimationContext Context;
};
struct CombatStageFrame { CombatStageActor Actor;CombatMotion Motion; };
struct CombatPaintAnchor {
    const char* Atlas=nullptr;
    int Cell=0;
    float SourceX=0,SourceY=0;
    bool Valid() const {return Atlas!=nullptr;}
};
struct CombatStageContact {
    StagePoint ActorContactFoot,TargetHit,Ground;
    float AttackScale=1,TargetScale=1;
    bool Painted=false;
};
inline float StageClassHeightScale(ClassId Class) {
    return Class==ClassId::Vampire?.95f:Class==ClassId::Werewolf?1.04f:.88f;
}
inline CombatStageLayout MakeCombatStageLayout(bool BossArena) {
    CombatStageLayout S;S.BossArena=BossArena;
    if(BossArena) {S.HumanScale=155.f/265.f;S.PlayerRawHeight=300.f*S.HumanScale;S.OrdinaryHeight=155.f;S.BossHeight=S.OrdinaryHeight*2.5f;}
    return S;
}
inline CombatStageActor MakeCombatActor(const CombatStageLayout& S,const CombatAnimationContext& C,
                                       int EnemyIndex=0,int EnemyCount=1) {
    CombatStageActor A;A.Context=C;
    A.Foot={C.Player?S.PlayerX:EnemyCount<=1?S.SingleEnemyX:S.SplitEnemyX+EnemyIndex*S.EnemySpacing,S.FloorY};
    A.Height=C.Player?S.PlayerRawHeight*StageClassHeightScale(C.Class):C.Kind==EnemyKind::Boss?S.BossHeight:S.OrdinaryHeight;
    A.GeometryScale=!C.Player&&C.Kind==EnemyKind::Boss?1.f:S.HumanScale;
    // Preserve the existing nonboss local-translation amplitude exactly.
    A.MotionHeight=C.Player&&!S.BossArena?300.f:A.Height;
    return A;
}
inline StagePoint StageRigPoint(const CombatStageFrame& F,float XUp,float YUp) {
    const auto P=DeformCombatVertex(F.Motion.Rig,XUp,YUp);
    return {F.Actor.Foot.X+P.X*F.Actor.Height,F.Actor.Foot.Y-P.Y*F.Actor.Height};
}
inline StagePoint StagePaintPoint(const CombatStageFrame& F,const CombatPaintAnchor& A) {
    const auto* Frame=A.Valid()?FindAtlasFrame(A.Atlas,A.Cell):nullptr;
    if(!Frame)return StageRigPoint(F,F.Actor.Context.Player?.29f:-.29f,.55f);
    return StageRigPoint(F,(A.SourceX-Frame->AnchorX)/Frame->ReferenceHeight,
                          (Frame->AnchorY-A.SourceY)/Frame->ReferenceHeight);
}
// These are original painted material/knuckle points, not the surrounding
// slash VFX. Coordinates were inspected on the unchanged native1254 atlases.
// The selected contact cell is the actual rendered follow key at Impact.
inline CombatPaintAnchor FindCombatPaintedAnchor(AnimationId Id,const CombatAnimationContext& C,int HeadVariant=0) {
    if(C.Player) {
        if(C.Ranged&&(Id==AnimationId::DaggerSlash||Id==AnimationId::AxeChop||Id==AnimationId::StaffStrike))return {};
        if(Id==AnimationId::UnarmedStrike) {
            if(C.Class==ClassId::Vampire)return {"vampire_unarmed_atlas",9,599,696};
            if(C.Class==ClassId::Werewolf)return {"werewolf_unarmed_atlas",9,640,715};
            return {"necromancer_unarmed_atlas",9,583,729};
        }
        if(Id==AnimationId::VampireBite||Id==AnimationId::SavageBite) {
            const bool Wolf=Id==AnimationId::SavageBite;
            const char* BodyName=Wolf?"werewolf_atlas":"vampire_atlas";
            const char* HeadName=Wolf?"werewolf_heads_atlas":"vampire_heads_atlas";
            const int Cell=Wolf?13:10,Variant=std::clamp(HeadVariant,0,3);
            const auto* B=FindAppearanceBodyFrame(BodyName,Cell);
            const auto* H=FindAppearanceHeadFrame(HeadName,Variant,static_cast<int>(B->View));
            // Actual mouth/teeth on each approved east-view replacement head.
            constexpr StagePoint VampireMouth[4]={{516,223},{522,524},{520,835},{519,1125}};
            constexpr StagePoint WolfMouth[4]={{539,198},{539,506},{539,818},{539,1117}};
            const auto P=Wolf?WolfMouth[Variant]:VampireMouth[Variant];
            const float Scale=B->HeadHeight/H->ReferenceHeight,Angle=B->RotationDegrees*.017453292519943295f;
            const float X=(P.X-H->NeckX)*Scale,Y=(P.Y-H->NeckY)*Scale;
            return {BodyName,Cell,B->NeckX+X*std::cos(Angle)-Y*std::sin(Angle),
                                 B->NeckY+X*std::sin(Angle)+Y*std::cos(Angle)};
        }
        if(Id==AnimationId::DaggerSlash&&!C.Ranged)return {"vampire_atlas",10,927,729};
        // The runtime alias resolves to *_atlas_v2, never the retained first
        // generation sheet. Key8 has the real waist-height axe edge, while
        // key14 has actual extended claws; key10 is the low axe recovery.
        if(Id==AnimationId::AxeChop||Id==AnimationId::RendingCleave)return {"werewolf_atlas",8,316,780};
        if(Id==AnimationId::WolfScratch)return {"werewolf_atlas",14,927,1014};
        if(Id==AnimationId::StaffStrike&&!C.Ranged)return {"necromancer_atlas",10,952,758};
        if(Id==AnimationId::BloodProjectile||Id==AnimationId::LifeSiphon)return {"vampire_atlas",13,509,989};
        if(Id==AnimationId::SoulBolt||Id==AnimationId::GraveDrain||Id==AnimationId::SoulShackle||Id==AnimationId::NightsVerdict)
            return {"necromancer_atlas",13,508,1005};
    } else {
        if(Id==AnimationId::BossFist)return {"enemies_atlas",7,917,452};
        if(Id==AnimationId::GuardBaton)return {"enemies_atlas",4,22,460};
        if(Id==AnimationId::PrisonerShiv)return {"enemies_atlas",5,328,511};
        if(Id==AnimationId::InfectedLunge)return {"additional_enemies_atlas",5,352,451};
        if(Id==AnimationId::UndeadClaw)return {"enemies_atlas",6,653,520};
        if(Id==AnimationId::AcolyteHex)return {"additional_enemies_atlas",4,165,502};
    }
    return {};
}
namespace CombatStageDetail {
inline float Smooth(float X) {X=std::clamp(X,0.f,1.f);return X*X*(3-2*X);}
inline float Ease(float P,float A,float B) {return Smooth((P-A)/(B-A));}
inline float BossContactArm(float TargetHeight,float ActorHeight=385.f) {
    // Constrained one-dimensional elbow/shoulder solve. Feet and torso stay
    // planted; the oversized fist meets the smaller target's upper torso.
    CombatRig R;R.Facing=-1;R.HipShift=-.014f;R.Lean=8;R.TorsoBend=8;R.HeadTilt=-3;
    const float Desired=.72f*TargetHeight/ActorHeight;
    float Low=0,High=30;
    for(int I=0;I<24;++I) {
        const float Angle=(Low+High)*.5f;R.ArmSwing=Angle;R.ForearmSwing=Angle*.65f;
        const auto P=DeformCombatVertex(R,(917.f-1110.f)/362.f,(669.f-452.f)/362.f);
        if(P.Y>Desired)Low=Angle;else High=Angle;
    }
    return (Low+High)*.5f;
}
inline CombatVertex PointAt(const CombatRig& R,const CombatPaintAnchor& A) {
    const auto* F=FindAtlasFrame(A.Atlas,A.Cell);
    return DeformCombatVertex(R,(A.SourceX-F->AnchorX)/F->ReferenceHeight,(F->AnchorY-A.SourceY)/F->ReferenceHeight);
}
inline float PlayerContactRatio(AnimationId Id) {
    return Id==AnimationId::SavageBite?.72f:Id==AnimationId::VampireBite?.68f:
        Id==AnimationId::WolfScratch?.62f:Id==AnimationId::UnarmedStrike?.55f:.58f;
}
inline CombatRig FitMaterialContactRig(AnimationId Id,const CombatRig& Original,const CombatPaintAnchor& A,float DesiredY,bool Player) {
    CombatRig Base=Original;Base.Facing=Player?1.f:-1.f;Base.WeaponLag=0;
    const bool Mouth=Player&&(Id==AnimationId::VampireBite||Id==AnimationId::SavageBite);
    if(Mouth) {
        // In these crouched painted poses the mouth lies inside the generic
        // arm influence band. Restrain those residual rotations; otherwise
        // the existing combined arm/torso follow-through drags the head down
        // near the ankle despite the source mouth being at shoulder height.
        Base.TorsoBend*=.35f;Base.HeadTilt*=.35f;
        Base.ArmSwing*=.15f;Base.ForearmSwing*=.15f;
    }
    if(!Player) {Base.Lean*=.35f;Base.TorsoBend*=.35f;Base.HeadTilt*=.35f;}
    auto Candidate=[&](float Angle) {
        CombatRig R=Base;
        if(Mouth)R.Lean=Angle;
        else {R.ArmSwing=Angle;R.ForearmSwing=Base.ForearmSwing+(Angle-Base.ArmSwing)*.65f;}
        return R;
    };
    auto Cost=[&](float Angle) {
        const auto P=PointAt(Candidate(Angle),A);
        // A second mathematical height solution can rotate the weapon or
        // mouth behind the actor. Reject that branch: attacks face right.
        return std::fabs(P.Y-DesiredY)+4.f*std::max(0.f,.08f-P.X*Base.Facing);
    };
    const float Limit=Mouth?35.f:80.f;
    float Best=-Limit,Error=100;
    for(int I=0;I<=80;++I) {
        const float Angle=-Limit+2*Limit*I/80.f;
        const float E=Cost(Angle);
        if(E<Error){Error=E;Best=Angle;}
    }
    float Low=std::max(-Limit,Best-2*Limit/80.f),High=std::min(Limit,Best+2*Limit/80.f);
    for(int I=0;I<24;++I) {
        const float A1=Low+(High-Low)/3,A2=High-(High-Low)/3;
        if(Cost(A1)<Cost(A2))High=A2;else Low=A1;
    }
    return Candidate((Low+High)*.5f);
}
inline CombatRig BlendContactRig(const CombatRig& From,const CombatRig& To,float W) {
    CombatRig R=From;R.Facing=To.Facing;
    R.Lean+=(To.Lean-R.Lean)*W;R.TorsoBend+=(To.TorsoBend-R.TorsoBend)*W;
    R.HeadTilt+=(To.HeadTilt-R.HeadTilt)*W;R.ArmSwing+=(To.ArmSwing-R.ArmSwing)*W;
    R.ForearmSwing+=(To.ForearmSwing-R.ForearmSwing)*W;R.WeaponLag+=(To.WeaponLag-R.WeaponLag)*W;
    return R;
}
}
inline CombatMotion SampleStageMotion(const CombatStageLayout& S,AnimationId Id,const CombatAnimationContext& C,
                                      float Elapsed,float TargetHeight,bool Reduced=false,int HeadVariant=0) {
    CombatMotion M=SampleCombatAnimation(Id,C,Elapsed,Reduced);
    if(Reduced&&IsMeleeAnimation(Id,C)) {
        // Preserve a real, continuous approach and return on the abbreviated
        // clock. Reduced motion suppresses camera/secondary motion; it cannot
        // leave the painted weapon at home while damage lands across the room.
        const auto Short=GetCombatClip(Id,C,true),Full=GetCombatClip(Id,C,false);
        M=SampleCombatAnimation(Id,C,std::clamp(Elapsed/Short.Duration,0.f,1.f)*Full.Duration,false);
        M.CameraImpulse=0;M.TargetRecoil*=.2f;M.Rig.Breath=0;M.Rig.ClothSway*=.35f;
    }
    // Correct material semantics in every stage: overhead axe9 -> horizontal
    // axe8 contact -> low axe10 recovery; scratch uses the genuine claw14.
    // Sizing and ordinary-stage spatial layout remain unchanged.
    if(C.Player&&!C.Ranged&&M.Phase==CombatAnimationPhase::Impact&&
       (Id==AnimationId::AxeChop||Id==AnimationId::RendingCleave||Id==AnimationId::WolfScratch)) {
        M.Cell=FindCombatPaintedAnchor(Id,C,HeadVariant).Cell;M.NextCell=M.Cell;M.PoseBlend=0;
    }
    const auto Clip=GetCombatClip(Id,C,Reduced);const float P=std::clamp(Elapsed/Clip.Duration,0.f,1.f);
    if(P>=1)return M;
    const float FitWeight=CombatStageDetail::Ease(P,Clip.Release,Clip.Impact)*(1-CombatStageDetail::Ease(P,Clip.ImpactEnd,Clip.RecoveryEnd));
    if(M.Phase==CombatAnimationPhase::Impact&&IsMeleeAnimation(Id,C)) {
        // PoseTrack exposes NextCell at the exact key boundary. The renderer
        // draws Cell directly, so contact must explicitly use the measured
        // material-bearing key throughout its complete contact interval.
        const auto A=FindCombatPaintedAnchor(Id,C,HeadVariant);
        if(A.Valid()) {M.Cell=C.Player?A.Cell:A.Cell/4;M.NextCell=M.Cell;M.PoseBlend=0;}
    }
    if(!C.Player&&C.Kind==EnemyKind::Boss&&Id==AnimationId::BossFist) {
        CombatRig Contact;Contact.Facing=-1;Contact.HipShift=-.014f;Contact.Lean=8;Contact.TorsoBend=8;Contact.HeadTilt=-3;
        Contact.ArmSwing=CombatStageDetail::BossContactArm(TargetHeight,S.BossHeight);Contact.ForearmSwing=Contact.ArmSwing*.65f;
        M.Rig=CombatStageDetail::BlendContactRig(M.Rig,Contact,FitWeight);
        M.Rig.HipShift+=(Contact.HipShift-M.Rig.HipShift)*FitWeight;
        M.LocalX+=( -.018f-M.LocalX)*FitWeight;M.LocalY*=(1-FitWeight);
    } else if(C.Player&&IsMeleeAnimation(Id,C)) {
        const auto Anchor=FindCombatPaintedAnchor(Id,C,HeadVariant);
        if(Anchor.Valid()) {
            const auto OriginalClip=GetCombatClip(Id,C,false);
            const auto Original=SampleCombatAnimation(Id,C,OriginalClip.Impact*OriginalClip.Duration,false);
            const float ActorHeight=S.PlayerRawHeight*StageClassHeightScale(C.Class);
            const float MotionHeight=S.BossArena?ActorHeight:300.f;
            const float Lift=Id==AnimationId::SavageBite?.08f:0.f;
            const float ContactY=Lift*ActorHeight/MotionHeight;
            const float Desired=CombatStageDetail::PlayerContactRatio(Id)-Lift;
            const auto Contact=CombatStageDetail::FitMaterialContactRig(Id,Original.Rig,Anchor,Desired,true);
            M.Rig=CombatStageDetail::BlendContactRig(M.Rig,Contact,FitWeight);
            M.Rig.HipShift+=(Contact.HipShift-M.Rig.HipShift)*FitWeight;
            M.LocalX+=(Original.LocalX-M.LocalX)*FitWeight;M.LocalY+=(ContactY-M.LocalY)*FitWeight;
        }
    } else if(!C.Player&&IsMeleeAnimation(Id,C)) {
        const auto Anchor=FindCombatPaintedAnchor(Id,C,HeadVariant);
        if(Anchor.Valid()) {
            const auto OriginalClip=GetCombatClip(Id,C,false);
            const auto Original=SampleCombatAnimation(Id,C,OriginalClip.Impact*OriginalClip.Duration,false);
            const float ActorHeight=C.Kind==EnemyKind::Boss?S.BossHeight:S.OrdinaryHeight;
            const auto Contact=CombatStageDetail::FitMaterialContactRig(Id,Original.Rig,Anchor,.54f*TargetHeight/ActorHeight,false);
            M.Rig=CombatStageDetail::BlendContactRig(M.Rig,Contact,FitWeight);
            M.Rig.HipShift+=(Contact.HipShift-M.Rig.HipShift)*FitWeight;
            M.LocalX+=(Original.LocalX-M.LocalX)*FitWeight;M.LocalY*=(1-FitWeight);
        }
    }
    return M;
}
inline CombatStageContact ResolveStageContact(const CombatStageLayout& S,const CombatStageActor& Actor,
                                             const CombatStageActor& Target,AnimationId Id,const CombatMotion& ContactMotion,
                                             const CombatPaintAnchor& Anchor) {
    CombatStageContact C;C.ActorContactFoot=Actor.Foot;C.Ground={Target.Foot.X,S.FloorY};
    C.AttackScale=Actor.GeometryScale;C.TargetScale=Target.GeometryScale;
    const bool TargetBoss=!Target.Context.Player&&Target.Context.Kind==EnemyKind::Boss;
    const float Side=Actor.Context.Player?-1.f:1.f;
    C.TargetHit={Target.Foot.X+Side*Target.Height*(TargetBoss?.18f:.08f),Target.Foot.Y-Target.Height*.54f};
    // Slam dust originates at Ground; body damage/blood still uses TargetHit.
    if(Id==AnimationId::BossSlam)return C;
    if(!IsMeleeAnimation(Id,Actor.Context))return C;
    const auto Paint=StagePaintPoint({Actor,ContactMotion},Anchor);
    const float OffsetX=Paint.X-Actor.Foot.X,OffsetY=Paint.Y-Actor.Foot.Y;
    C.TargetHit.Y=Actor.Foot.Y-ContactMotion.LocalY*Actor.MotionHeight+OffsetY;
    C.ActorContactFoot.X=C.TargetHit.X-OffsetX-ContactMotion.LocalX*Actor.MotionHeight;
    C.Painted=Anchor.Valid();
    return C;
}
inline CombatStageFrame PoseStageActor(const CombatStageActor& Base,const CombatMotion& Motion,
                                      const CombatStageContact& Contact,float Recoil=0) {
    CombatStageFrame F{Base,Motion};
    F.Actor.Foot.X+=Motion.Travel*(Contact.ActorContactFoot.X-Base.Foot.X)+Motion.LocalX*Base.MotionHeight;
    F.Actor.Foot.Y-=Motion.LocalY*Base.MotionHeight;
    F.Actor.Foot.X+=(Base.Context.Player?-1.f:1.f)*Recoil*21.f*Base.GeometryScale;
    return F;
}
inline StagePoint StageDefaultLaunch(const CombatStageFrame& F) {return StageRigPoint(F,F.Actor.Context.Player?.23f:-.23f,.53f);}
inline float StageGroundDistance(const CombatStageLayout& S,const CombatStageContact& C) {return std::max(0.f,S.FloorY-C.TargetHit.Y);}
inline BloodDrop SampleStageBloodDrop(const CombatStageLayout& S,const CombatStageContact& C,
                                     std::uint32_t Seed,int Index,float Age,float Direction,float Strength) {
    const float Scale=std::max(.01f,C.TargetScale);
    auto D=SampleBloodDrop(Seed,Index,Age,Direction,StageGroundDistance(S,C)/Scale,Strength);
    D.X*=Scale;D.Y*=Scale;D.TrailX*=Scale;D.TrailY*=Scale;D.Radius*=Scale;
    D.FloorX*=Scale;D.FloorY*=Scale;D.StainRadius*=Scale;
    return D;
}
} // namespace Malediction
