#pragma once
// Source-measured held-item presentation. No combat rules or PNG pixels change.
#include "CombatStageLayout.h"
#include "VisualTextureLayout.h"
#include <array>

namespace Malediction {
enum class CombatHeldPropKind { None, HealingBottle, ResourceBottle, Bow, Crossbow, Focus };
struct CombatHeldPose {
    const char* BodyAtlas=nullptr;
    CombatMotion Motion;
    CombatPaintAnchor Grip,Support;
    AtlasPixelRect Foreground[2]{};
    int ForegroundCount=0;
    CombatHeldPropKind Kind=CombatHeldPropKind::None;
    StagePoint MouthSource;
    float Raise=0,Draw=0,BottleScaleRatio=0;
    bool Active=false;
};
struct CombatHeldItem {
    const char* Atlas="ui_items_vfx_atlas";
    int Cell=0;
    TextureRect Ink{};
    StagePoint SourceGrip,SourceTip,SourceSupport;
    float Scale=1,Angle=0;
    StagePoint Grip,Support,HandSupport,Mouth;
    bool Mirror=false,DrawString=false;
};
namespace CombatHeldDetail {
inline StagePoint HeadPoint(ClassId Class,const char* BodyAtlas,int Cell,int Variant) {
    constexpr StagePoint V[4]={{516,223},{522,524},{520,835},{519,1125}};
    constexpr StagePoint W[4]={{539,198},{539,506},{539,818},{539,1117}};
    constexpr StagePoint N[4]={{500,200},{506,495},{511,801},{509,1097}};
    Variant=std::clamp(Variant,0,3);
    const auto* B=FindAppearanceBodyFrame(BodyAtlas,Cell);if(!B)return {};
    const auto* H=FindAppearanceHeadFrame(Class==ClassId::Vampire?"vampire_heads_atlas":Class==ClassId::Werewolf?"werewolf_heads_atlas":"necromancer_heads_atlas",Variant,static_cast<int>(B->View));
    if(!H||H->ReferenceHeight<=0)return {B->NeckX,B->NeckY};
    const auto P=Class==ClassId::Vampire?V[Variant]:Class==ClassId::Werewolf?W[Variant]:N[Variant];
    const float S=B->HeadHeight/H->ReferenceHeight,A=B->RotationDegrees*.017453292519943295f;
    const float X=(P.X-H->NeckX)*S,Y=(P.Y-H->NeckY)*S;
    return {B->NeckX+X*std::cos(A)-Y*std::sin(A),B->NeckY+X*std::sin(A)+Y*std::cos(A)};
}
inline CombatVertex At(const CombatRig& R,const CombatPaintAnchor& A) {
    const auto* F=FindAtlasFrame(A.Atlas,A.Cell);
    if(!F||F->ReferenceHeight<=0)return {};
    return DeformCombatVertex(R,(A.SourceX-F->AnchorX)/F->ReferenceHeight,(F->AnchorY-A.SourceY)/F->ReferenceHeight);
}
inline CombatRig DrinkRig(const CombatPaintAnchor& Grip,StagePoint Mouth,bool Wolf) {
    CombatPaintAnchor MouthAnchor=Grip;MouthAnchor.SourceX=Mouth.X;MouthAnchor.SourceY=Mouth.Y;
    auto Candidate=[](float A,float F) {CombatRig R;R.ArmSwing=A;R.ForearmSwing=F;return R;};
    auto Cost=[&](float A,float F) {
        const auto R=Candidate(A,F);const auto H=At(R,Grip),M=At(R,MouthAnchor);
        const float X=H.X-M.X-(Wolf?.02f:.115f),Y=H.Y-M.Y+(Wolf?.06f:.045f);
        return X*X+Y*Y+.0000001f*(A*A+F*F);
    };
    float BA=0,BF=0,Best=100;
    for(int A=-35;A<=35;A+=5)for(int F=-45;F<=45;F+=5) {
        const float E=Cost(static_cast<float>(A),static_cast<float>(F));if(E<Best){Best=E;BA=static_cast<float>(A);BF=static_cast<float>(F);}
    }
    for(float Step=2.5f;Step>=.078f;Step*=.5f) {
        bool Improved=true;int Attempts=0;
        while(Improved&&Attempts++<50) {Improved=false;
            for(int AX=-1;AX<=1;++AX)for(int FX=-1;FX<=1;++FX) {
                const float A=std::clamp(BA+AX*Step,-35.f,35.f),F=std::clamp(BF+FX*Step,-45.f,45.f),E=Cost(A,F);
                if(E<Best){Best=E;BA=A;BF=F;Improved=true;}
            }
        }
    }
    return Candidate(BA,BF);
}
inline const CombatRig& CachedDrinkRig(ClassId Class,int HeadVariant) {
    // Canonical body keys/landmarks never change with battle geometry. Solve
    // each of the twelve class/head combinations once, not once per HUD draw.
    static const std::array<CombatRig,12> Rigs=[] {
        std::array<CombatRig,12> Result{};
        for(int C=0;C<3;++C)for(int V=0;V<4;++V) {
            const ClassId K=static_cast<ClassId>(C);
            const CombatPaintAnchor G=C==0?CombatPaintAnchor{"vampire_unarmed_atlas",12,235,985}:
                C==1?CombatPaintAnchor{"werewolf_unarmed_atlas",8,270,750}:CombatPaintAnchor{"necromancer_unarmed_atlas",12,211,996};
            Result[static_cast<size_t>(C*4+V)]=DrinkRig(G,HeadPoint(K,G.Atlas,G.Cell,V),C==1);
        }
        return Result;
    }();
    return Rigs[static_cast<size_t>(std::clamp(static_cast<int>(Class),0,2)*4+std::clamp(HeadVariant,0,3))];
}
inline StagePoint Rotate(StagePoint P,float A) {return {P.X*std::cos(A)-P.Y*std::sin(A),P.X*std::sin(A)+P.Y*std::cos(A)};}
}
inline CombatHeldPose SampleCombatHeldPose(AnimationId Id,const CombatAnimationContext& C,float Elapsed,bool Reduced=false,int HeadVariant=0) {
    CombatHeldPose P;P.Motion=SampleCombatAnimation(Id,C,Elapsed,Reduced);
    if(!C.Player||static_cast<int>(C.Class)<0||static_cast<int>(C.Class)>2)return P;
    const auto Clip=GetCombatClip(Id,C,Reduced);const float T=std::clamp(Elapsed/Clip.Duration,0.f,1.f);
    const bool Drink=Id==AnimationId::Drink;
    const bool Ranged=C.Ranged&&(Id==AnimationId::DaggerSlash||Id==AnimationId::AxeChop||Id==AnimationId::StaffStrike);
    if(!Drink&&!Ranged)return P;
    P.Active=T>0&&T<1;P.Motion.Rig=CombatRig{};P.Motion.Travel=0;P.Motion.LocalX=0;P.Motion.LocalY=0;
    P.BodyAtlas=C.Class==ClassId::Vampire?"vampire_unarmed_atlas":C.Class==ClassId::Werewolf?"werewolf_unarmed_atlas":Drink?"necromancer_unarmed_atlas":"necromancer_atlas";
    const int Cell=Drink&&C.Class!=ClassId::Werewolf?12:8;
    P.Motion.Cell=Cell;P.Motion.NextCell=Cell;P.Motion.PoseBlend=0;
    if(Drink) {
        if(C.Class==ClassId::Vampire){P.Grip={P.BodyAtlas,Cell,235,985};P.Foreground[0]={216,962,254,1005};}
        else if(C.Class==ClassId::Werewolf){P.Grip={P.BodyAtlas,Cell,270,750};P.Foreground[0]={267,716,294,757};P.Foreground[1]={248,739,267,757};}
        else {P.Grip={P.BodyAtlas,Cell,211,996};P.Foreground[0]={195,977,226,1017};}
        P.ForegroundCount=C.Class==ClassId::Werewolf?2:1;P.Kind=CombatHeldPropKind::HealingBottle;
        P.MouthSource=CombatHeldDetail::HeadPoint(C.Class,P.BodyAtlas,Cell,std::clamp(HeadVariant,0,3));
        P.Raise=CombatStageDetail::Ease(T,.06f,Clip.Impact)*(1-CombatStageDetail::Ease(T,Clip.ImpactEnd,.96f));
        const auto& Rig=CombatHeldDetail::CachedDrinkRig(C.Class,HeadVariant);
        auto ContactRig=Rig;ContactRig.HeadTilt=-3.f;
        auto MA=P.Grip;MA.SourceX=P.MouthSource.X;MA.SourceY=P.MouthSource.Y;
        const auto GH=CombatHeldDetail::At(ContactRig,P.Grip),MH=CombatHeldDetail::At(ContactRig,MA);
        P.BottleScaleRatio=std::hypot(GH.X-MH.X,GH.Y-MH.Y)/(C.Class==ClassId::Werewolf?42.f:130.f);
        P.Motion.Rig.ArmSwing=Rig.ArmSwing*P.Raise;P.Motion.Rig.ForearmSwing=Rig.ForearmSwing*P.Raise;
        P.Motion.Rig.HeadTilt=-3.f*P.Raise;
        return P;
    }
    P.Draw=CombatStageDetail::Ease(T,.05f,Clip.Release)*(1-CombatStageDetail::Ease(T,Clip.Release,Clip.ImpactEnd));
    if(C.Class==ClassId::Vampire) {
        P.Kind=CombatHeldPropKind::Bow;P.Grip={P.BodyAtlas,Cell,230,741};P.Support={P.BodyAtlas,Cell,136,726};
        P.Foreground[0]={211,724,249,758};P.Foreground[1]={120,708,153,748};P.ForegroundCount=2;
        P.Motion.Rig.ArmSwing=-5.f*P.Draw;P.Motion.Rig.RearArmSwing=-18.f*P.Draw;
    } else if(C.Class==ClassId::Werewolf) {
        P.Kind=CombatHeldPropKind::Crossbow;P.Grip={P.BodyAtlas,Cell,164,758};P.Support={P.BodyAtlas,Cell,272,738};
        P.Foreground[0]={146,742,181,780};P.Foreground[1]={267,716,294,757};P.ForegroundCount=2;
        P.Motion.Rig.ArmSwing=-4.f*P.Draw;P.Motion.Rig.RearArmSwing=3.f*P.Draw;
    } else {
        P.Kind=CombatHeldPropKind::Focus;P.Grip={P.BodyAtlas,Cell,223,755};P.Support={P.BodyAtlas,Cell,264,718};
        P.Foreground[0]={211,745,235,767};P.ForegroundCount=1;
        P.Motion.Rig.ArmSwing=-5.f*P.Draw;P.Motion.Rig.ForearmSwing=4.f*P.Draw;
    }
    P.Motion.Rig.Lean=-2.f*P.Draw;P.Motion.Rig.ClothSway=.002f*std::sin(T*6.283185307f);
    return P;
}
inline CombatHeldItem ResolveCombatHeldItem(const CombatStageFrame& F,const CombatHeldPose& P,bool Tonic=false) {
    if(!P.Active||!P.Grip.Valid()){CombatHeldItem Empty;Empty.Atlas=nullptr;return Empty;}
    CombatHeldItem I;I.Grip=StagePaintPoint(F,P.Grip);I.Cell=P.Kind==CombatHeldPropKind::Bow?4:P.Kind==CombatHeldPropKind::Crossbow?3:Tonic?6:5;
    if(P.Kind==CombatHeldPropKind::Focus){I.Atlas=nullptr;I.Support=StagePaintPoint(F,P.Support);return I;}
    I.Ink=*FindVisualTextureRect(I.Atlas,I.Cell);
    if(P.Kind==CombatHeldPropKind::Bow) {
        I.SourceGrip={128,480};I.SourceSupport={199,486};I.SourceTip={276,354};
        I.Scale=F.Actor.Height*.56f/300.f;I.Angle=.698131701f;I.Mirror=true;I.DrawString=true;
        I.HandSupport=StagePaintPoint(F,P.Support);
        StagePoint Rest{-(I.SourceSupport.X-I.SourceGrip.X),I.SourceSupport.Y-I.SourceGrip.Y};
        Rest=CombatHeldDetail::Rotate(Rest,I.Angle);Rest={I.Grip.X+Rest.X*I.Scale,I.Grip.Y+Rest.Y*I.Scale};
        I.Support={Rest.X+(I.HandSupport.X-Rest.X)*P.Draw,Rest.Y+(I.HandSupport.Y-Rest.Y)*P.Draw};return I;
    }
    if(P.Kind==CombatHeldPropKind::Crossbow) {
        I.SourceGrip={1043,243};I.SourceSupport={1154,118};I.SourceTip={1217,67};
        I.Support=StagePaintPoint(F,P.Support);
        I.HandSupport=I.Support;
        const float SX=I.SourceSupport.X-I.SourceGrip.X,SY=I.SourceSupport.Y-I.SourceGrip.Y;
        const float DX=I.Support.X-I.Grip.X,DY=I.Support.Y-I.Grip.Y;
        I.Scale=std::sqrt((DX*DX+DY*DY)/(SX*SX+SY*SY));I.Angle=std::atan2(DY,DX)-std::atan2(SY,SX);return I;
    }
    const bool Wolf=F.Actor.Context.Class==ClassId::Werewolf;
    I.SourceGrip=Tonic?StagePoint{786,Wolf?442.f:530.f}:StagePoint{476,Wolf?442.f:530.f};
    // Crop the authored cork above the metal neck. Pixels are unchanged; the
    // actual open neck rim is sampled while the bottle is being consumed.
    I.Ink.Top=398;
    I.SourceTip=Tonic?StagePoint{786,400}:StagePoint{476,400};
    CombatPaintAnchor A=P.Grip;A.SourceX=P.MouthSource.X;A.SourceY=P.MouthSource.Y;I.Mouth=StagePaintPoint(F,A);
    const float DX=I.Mouth.X-I.Grip.X,DY=I.Mouth.Y-I.Grip.Y;
    const float ContactAngle=std::atan2(DY,DX)+1.570796327f;
    I.Angle=ContactAngle*P.Raise;
    // Fit a rigid bottle neck to the real mouth only after the physical hand
    // approaches. This changes bottle scale within an anatomy-checked bound,
    // never blood/effect positions or the arm itself.
    I.Scale=F.Actor.Height*P.BottleScaleRatio;
    return I;
}
inline StagePoint SampleCombatHeldItemVertex(const CombatHeldItem& I,float X,float Y) {
    if(!I.Atlas)return I.Grip;
    StagePoint P{(X-I.SourceGrip.X)*(I.Mirror?-1.f:1.f),Y-I.SourceGrip.Y};
    P=CombatHeldDetail::Rotate(P,I.Angle);P={I.Grip.X+P.X*I.Scale,I.Grip.Y+P.Y*I.Scale};
    if(I.DrawString) {
        // Only the original painted string band deforms. The textured bow
        // limbs and grip stay rigid; endpoints retain their own positions.
        const float StringX=Y<486?278.f+(199.f-278.f)*(Y-367.f)/119.f:199.f+(112.f-199.f)*(Y-486.f)/108.f;
        const float Band=1-CombatStageDetail::Ease(std::fabs(X-StringX),5,15);
        const float Along=Y<486?CombatStageDetail::Ease(Y,367,486):1-CombatStageDetail::Ease(Y,486,594);
        StagePoint Rest{(I.SourceSupport.X-I.SourceGrip.X)*(I.Mirror?-1.f:1.f),I.SourceSupport.Y-I.SourceGrip.Y};
        Rest=CombatHeldDetail::Rotate(Rest,I.Angle);Rest={I.Grip.X+Rest.X*I.Scale,I.Grip.Y+Rest.Y*I.Scale};
        P.X+=(I.Support.X-Rest.X)*Band*Along;P.Y+=(I.Support.Y-Rest.Y)*Band*Along;
    }
    return P;
}
inline StagePoint CombatHeldLaunch(const CombatStageFrame& F,const CombatHeldPose& P,const CombatHeldItem& I) {
    if(P.Kind==CombatHeldPropKind::Focus)return StagePaintPoint(F,P.Support);
    if(P.Kind==CombatHeldPropKind::Crossbow)return SampleCombatHeldItemVertex(I,I.SourceTip.X,I.SourceTip.Y);
    return {I.Grip.X+F.Actor.Height*.06f,I.Grip.Y};
}
}
