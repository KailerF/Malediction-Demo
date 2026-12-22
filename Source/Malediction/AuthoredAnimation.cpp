#include "AuthoredAnimation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Malediction {
#include "AuthoredAnimationData.inl"
namespace {
bool Finite(float value) {return std::isfinite(value);}
bool RectValid(const AtlasPixelRect& rect,int w,int h,bool allowEmpty=false) {
    if(allowEmpty&&rect.Left==0&&rect.Top==0&&rect.Right==0&&rect.Bottom==0)return true;
    return rect.Left>=0&&rect.Top>=0&&rect.Right<=w&&rect.Bottom<=h&&rect.Width()>0&&rect.Height()>0;
}
bool Inside(const AtlasPixelRect& outer,const AtlasPixelRect& inner) {
    return inner.Left>=outer.Left&&inner.Top>=outer.Top&&inner.Right<=outer.Right&&inner.Bottom<=outer.Bottom;
}
bool OwnedPoint(const AuthoredFrame& f,const CombatVertex& p) {
    if(!Finite(p.X)||!Finite(p.Y))return false;
    for(unsigned i=0;i<AuthoredSourcePatchCount(f);++i) {const auto& r=GetAuthoredSourcePatch(f,i);
        if(p.X>=r.Left&&p.X<r.Right&&p.Y>=r.Top&&p.Y<r.Bottom)return true;}
    return false;
}
bool ValidDrink(const AuthoredFrame& f,int w,int h) {
    const auto& d=f.Drink;if(!d.Present)return !d.Contact&&!d.LipVisible&&!d.BottleVisible;
    const auto& b=d.BottleBounds;const auto& head=f.Appearance.Head;
    if(!OwnedPoint(f,d.Mouth)||!OwnedPoint(f,d.Grip)
        ||(d.LipVisible&&!OwnedPoint(f,d.BottleLip))||(!d.LipVisible&&(d.Contact||d.BottleLip.X!=0||d.BottleLip.Y!=0))
        ||!Finite(f.Appearance.HeadHeight)||f.Appearance.HeadHeight<=0
        ||std::abs(f.Appearance.HeadHeight-static_cast<float>(head.Height()))>.001f)return false;
    if(d.Mouth.X<head.Left||d.Mouth.X>=head.Right||d.Mouth.Y<head.Top||d.Mouth.Y>=head.Bottom)return false;
    if(!d.BottleVisible)return !d.Contact&&!d.LipVisible&&b.Left==0&&b.Top==0&&b.Right==0&&b.Bottom==0;
    if(!RectValid(b,w,h)||!Inside(f.Sprite.Source,b))return false;
    if(d.Grip.X<b.Left-2||d.Grip.X>=b.Right+2||d.Grip.Y<b.Top-2||d.Grip.Y>=b.Bottom+2
        ||(d.LipVisible&&(d.BottleLip.X<b.Left||d.BottleLip.X>=b.Right||d.BottleLip.Y<b.Top||d.BottleLip.Y>=b.Bottom)))return false;
    const float longest=static_cast<float>(std::max(b.Width(),b.Height()));
    if((d.Contact&&longest<f.Appearance.HeadHeight*.20f)||longest>f.Appearance.HeadHeight*1.2f)return false;
    const float dx=d.Mouth.X-d.BottleLip.X,dy=d.Mouth.Y-d.BottleLip.Y;
    return !d.Contact||std::hypot(dx,dy)<=std::max(2.f,f.Appearance.HeadHeight*.06f);
}
float CyclePhase(double distance,float stride) {
    const double phase=std::fmod(std::fmod(distance,static_cast<double>(stride))/stride,1.0);
    const float result=static_cast<float>(phase<0?phase+1:phase);
    return result>=1?0:result;
}
}
bool ValidAuthoredFrame(const AuthoredFrame& f,int w,int h) {
    const auto& s=f.Sprite;const auto& a=f.Appearance;
    if(!RectValid(f.FurMouthRect,w,h,true)||(f.FurMouthRect.Width()>0&&!Inside(s.Source,f.FurMouthRect)))return false;
    if(!RectValid(f.FurEyeRect,w,h,true)||(f.FurEyeRect.Width()>0&&!Inside(s.Source,f.FurEyeRect)))return false;
    if(w<=0||h<=0||!RectValid(s.Source,w,h)||!RectValid(s.Ink,w,h)||!Inside(s.Source,s.Ink)
        ||!Finite(s.AnchorX)||!Finite(s.AnchorY)||!Finite(s.ReferenceHeight)||s.ReferenceHeight<=0
        ||s.AnchorX<s.Source.Left||s.AnchorX>s.Source.Right||s.AnchorY<s.Source.Top||s.AnchorY>s.Source.Bottom
        ||s.ForeignPixels!=0||!Finite(f.EndFraction)||f.EndFraction<=0||f.EndFraction>1)return false;
    if(!RectValid(a.Head,w,h)||!Inside(s.Source,a.Head)||!Finite(a.NeckX)||!Finite(a.NeckY)
        ||a.NeckX<s.Source.Left||a.NeckX>s.Source.Right||a.NeckY<s.Source.Top||a.NeckY>s.Source.Bottom
        ||!Finite(a.HeadHeight)||a.HeadHeight<=0||!Finite(a.RotationDegrees)
        ||static_cast<unsigned>(a.View)>3||!Finite(a.ClothX)||!Finite(a.ClothY)
        ||a.ClothX<s.Source.Left||a.ClothX>=s.Source.Right||a.ClothY<s.Source.Top||a.ClothY>=s.Source.Bottom
        ||a.HeadRectCount<1||a.HeadRectCount>3||a.ForegroundRectCount<0||a.ForegroundRectCount>2)return false;
    for(const auto& r:a.Skin)if(!RectValid(r,w,h,true)||(r.Width()>0&&!Inside(s.Source,r)))return false;
    for(int i=0;i<a.HeadRectCount;++i)if(!RectValid(a.HeadRects[i],w,h)||!Inside(s.Source,a.HeadRects[i]))return false;
    for(int i=0;i<a.ForegroundRectCount;++i)if(!RectValid(a.ForegroundRects[i],w,h)||!Inside(s.Source,a.ForegroundRects[i]))return false;
    if(!RectValid(f.FaceRect,w,h,true)||(f.FaceRect.Width()>0&&!Inside(a.Head,f.FaceRect)))return false;
    if(f.HasWeaponContact&&(!Finite(f.WeaponContact.X)||!Finite(f.WeaponContact.Y)
        ||f.WeaponContact.X<s.Source.Left||f.WeaponContact.X>=s.Source.Right
        ||f.WeaponContact.Y<s.Source.Top||f.WeaponContact.Y>=s.Source.Bottom))return false;
    if(f.HasSeatContact&&(!Finite(f.SeatContact.X)||!Finite(f.SeatContact.Y)
        ||f.SeatContact.X<s.Source.Left||f.SeatContact.X>=s.Source.Right
        ||f.SeatContact.Y<s.Source.Top||f.SeatContact.Y>=s.Source.Bottom))return false;
    if((f.SourcePatchCount==0)!=(f.SourcePatches==nullptr)||f.SourcePatchCount>64)return false;
    for(unsigned i=0;i<f.SourcePatchCount;++i) {
        const auto& p=f.SourcePatches[i];if(!RectValid(p,w,h)||!Inside(s.Source,p))return false;
        for(unsigned j=0;j<i;++j) {const auto& q=f.SourcePatches[j];
            if(p.Left<q.Right&&p.Right>q.Left&&p.Top<q.Bottom&&p.Bottom>q.Top)return false;}
    }
    if((f.FurBodyRectCount==0)!=(f.FurBodyRects==nullptr)||f.FurBodyRectCount>64)return false;
    for(unsigned i=0;i<f.FurBodyRectCount;++i)if(!RectValid(f.FurBodyRects[i],w,h)||!Inside(s.Source,f.FurBodyRects[i]))return false;
    return ValidDrink(f,w,h);
}
unsigned AuthoredSourcePatchCount(const AuthoredFrame& f) {return f.SourcePatchCount?f.SourcePatchCount:1;}
const AtlasPixelRect& GetAuthoredSourcePatch(const AuthoredFrame& f,unsigned index) {
    return f.SourcePatches&&index<f.SourcePatchCount?f.SourcePatches[index]:f.Sprite.Source;
}
bool ValidAuthoredBank(const AuthoredBank& bank) {
    if(!bank.MetadataReady||!bank.TextureName||!bank.TextureName[0]||!bank.Frames||bank.Count<2||bank.Count>64)return false;
    if(bank.MixedNativeResolution&&(bank.Context.Player||bank.Purpose!=AuthoredBankPurpose::Combat))return false;
    if(!bank.Context.Player&&!bank.RetainSourceHead0)return false;
    if(bank.HeadVariant < -1 || bank.HeadVariant > 3 || (!bank.Context.Player && bank.HeadVariant != -1)
        || (bank.HeadVariant >= 0 && !bank.RetainSourceHead0))return false;
    if(static_cast<unsigned>(bank.Purpose)>static_cast<unsigned>(AuthoredBankPurpose::CompleteBody)
        ||static_cast<int>(bank.Direction)<-1||static_cast<int>(bank.Direction)>3
        ||static_cast<unsigned>(bank.WorldAction)>static_cast<unsigned>(AuthoredWorldAction::Run)
        ||!Finite(bank.CycleSeconds)||bank.CycleSeconds<=0)return false;
    if(bank.Purpose==AuthoredBankPurpose::CompleteBody) {
        if(!bank.Context.Player||bank.HeadVariant<0||bank.Count!=16||bank.Direction!=AuthoredDirection::Any
            ||bank.WorldAction!=AuthoredWorldAction::Idle)return false;
    } else if(bank.Purpose!=AuthoredBankPurpose::Combat) {
        const bool Locomotion=bank.WorldAction==AuthoredWorldAction::Idle||bank.WorldAction==AuthoredWorldAction::Walk||bank.WorldAction==AuthoredWorldAction::Run;
        if((bank.Purpose==AuthoredBankPurpose::Locomotion)!=Locomotion)return false;
    }
    if((bank.BankName&&!bank.BankName[0])||!Finite(bank.FurSourceFamilyGain)||bank.FurSourceFamilyGain<=0
        ||(bank.FurMaskTexture&&(!bank.FurMaskTexture[0]||!bank.Context.Player||bank.Context.Class!=ClassId::Werewolf))
        ||(bank.ClothMaskTexture&&(!bank.ClothMaskTexture[0]||!bank.Context.Player)))return false;
    if(bank.RestFrame < -1 || bank.RestFrame>=static_cast<int>(bank.Count)
        ||!Finite(bank.StrideTiles)||bank.StrideTiles<0)return false;
    if(bank.RestFrame>=0||bank.WalkFrameCount||bank.StrideTiles>0) {
        if(bank.Purpose!=AuthoredBankPurpose::Locomotion
            ||(bank.WorldAction!=AuthoredWorldAction::Walk&&bank.WorldAction!=AuthoredWorldAction::Run))return false;
        if(bank.WalkFrameCount&&(bank.WalkFrameCount<2||bank.WalkFirstFrame>=bank.Count
            ||bank.WalkFrameCount>bank.Count-bank.WalkFirstFrame))return false;
        if(bank.RestFrame>=0&&bank.WalkFrameCount&&static_cast<unsigned>(bank.RestFrame)>=bank.WalkFirstFrame
            &&static_cast<unsigned>(bank.RestFrame)<bank.WalkFirstFrame+bank.WalkFrameCount)return false;
    }
    if(bank.WorldAction==AuthoredWorldAction::Run) {
        if(bank.Purpose!=AuthoredBankPurpose::Locomotion||bank.Direction==AuthoredDirection::Any
            ||bank.WalkFrameCount<8||bank.StrideTiles<=0||!bank.Looping||!bank.RetainSourceHead0
            ||(bank.Context.Player&&bank.HeadVariant<0))return false;
    }
    const bool Drink=bank.Purpose==AuthoredBankPurpose::Combat&&bank.Animation==AnimationId::Drink;
    const bool Dodge=bank.Purpose==AuthoredBankPurpose::Combat&&bank.Animation==AnimationId::Dodge;
    const auto& clearance=bank.Dodge;
    if(clearance.Present!=Dodge)return false;
    if(Dodge) {
        if(!bank.Context.Player||bank.Context.Ranged||bank.HeadVariant<0||!bank.RetainSourceHead0||bank.Looping
            ||clearance.ClearFirstFrame==0||clearance.ClearFrameCount<2||clearance.ClearFirstFrame>=bank.Count
            ||clearance.ClearFrameCount>=bank.Count-clearance.ClearFirstFrame
            ||!Finite(clearance.ClearBeginFraction)||!Finite(clearance.ClearEndFraction)
            ||!Finite(clearance.MaxSilhouetteHeightFraction)||!Finite(clearance.NeutralHeadHeightFraction)
            ||clearance.ClearBeginFraction<=0||clearance.ClearBeginFraction>=clearance.ClearEndFraction||clearance.ClearEndFraction>=1
            ||clearance.MaxSilhouetteHeightFraction<=0||clearance.NeutralHeadHeightFraction<=clearance.MaxSilhouetteHeightFraction)return false;
        if(std::abs(clearance.ClearBeginFraction-bank.Frames[clearance.ClearFirstFrame-1].EndFraction)>.000001f
            ||std::abs(clearance.ClearEndFraction-bank.Frames[clearance.ClearFirstFrame+clearance.ClearFrameCount-1].EndFraction)>.000001f)return false;
    }
    if(bank.DrinkEquipmentIndependent&&(!Drink||!bank.Context.Player||bank.Context.Ranged||bank.Unarmed||bank.HeadVariant<0))return false;
    if(Drink&&(!bank.Context.Player||bank.Context.Ranged||bank.HeadVariant<0||!bank.RetainSourceHead0||bank.Count<6))return false;
    unsigned sipKeys=0;bool sipEnded=false;float sipStart=1,sipEnd=0;
    float previous=0;
    const float reference=bank.Frames[0].Sprite.ReferenceHeight;
    for(unsigned i=0;i<bank.Count;++i) {
        const auto& f=bank.Frames[i];
        if(!ValidAuthoredFrame(f,bank.TextureWidth,bank.TextureHeight)||f.EndFraction<=previous
            ||(!bank.MixedNativeResolution&&std::abs(f.Sprite.ReferenceHeight-reference)>.001f))return false;
        if(f.FurBodyRectCount&&(!bank.Context.Player||bank.Context.Class!=ClassId::Werewolf))return false;
        if(f.Drink.Present!=Drink)return false;
        if(Drink) {
            if(f.Drink.Contact) {if(i==0||i+1==bank.Count||sipEnded)return false;if(!sipKeys)sipStart=previous;++sipKeys;sipEnd=f.EndFraction;}
            else if(sipKeys)sipEnded=true;
        }
        previous=f.EndFraction;
    }
    if(Drink) {const auto clip=GetCombatClip(AnimationId::Drink,bank.Context,false);
        if(sipKeys<2||sipStart>clip.Impact||sipEnd<clip.ImpactEnd)return false;}
    return std::abs(previous-1.f)<.000001f;
}
bool AuthoredBankMatchesEquipment(const AuthoredBank& bank,bool unarmed) {
    return bank.Unarmed==unarmed||(bank.DrinkEquipmentIndependent&&ValidAuthoredBank(bank));
}
bool AuthoredBankMatchesHead(const AuthoredBank& bank,int headVariant) {
    if(headVariant<0||headVariant>3)return false;
    // Vampire head choices are complete attached-body identities. Historical
    // generic Vampire art is the original head0, never a template-head canvas.
    if(bank.Context.Player&&bank.Context.Class==ClassId::Vampire&&bank.HeadVariant==-1)return headVariant==0;
    return bank.HeadVariant==-1||bank.HeadVariant==headVariant;
}
bool AuthoredRetainsSourceHead(const AuthoredBank& bank,int headVariant) {
    return AuthoredBankMatchesHead(bank,headVariant)
        &&(!bank.Context.Player||bank.HeadVariant>=0||(headVariant==0&&bank.RetainSourceHead0));
}
const AuthoredBank* FindAuthoredBank(AnimationId id,const CombatAnimationContext& context,bool unarmed,int headVariant) {
    if(id==AnimationId::Dodge)return FindAuthoredDodgeBank(context,unarmed,headVariant);
    if(headVariant<0||headVariant>3)return nullptr;
    for(int pass=0;pass<2;++pass)for(const auto& bank:AuthoredAnimationData::Banks) {
        if(bank.Purpose!=AuthoredBankPurpose::Combat)continue;
        if(pass==0?bank.HeadVariant!=headVariant:bank.HeadVariant!=-1)continue;
        if(bank.Animation!=id||bank.Context.Player!=context.Player||bank.Context.Ranged!=context.Ranged||!AuthoredBankMatchesEquipment(bank,unarmed))continue;
        if(!AuthoredBankMatchesHead(bank,headVariant))continue;
        if(context.Player?(bank.Context.Class!=context.Class):(bank.Context.Kind!=context.Kind))continue;
        if(ValidAuthoredBank(bank))return &bank;
    }
    return nullptr;
}
const AuthoredBank* FindAuthoredDodgeBank(const AuthoredBank* banks,unsigned count,
    const CombatAnimationContext& context,bool unarmed,int headVariant) {
    if(!banks||!context.Player||context.Ranged||headVariant<0||headVariant>3)return nullptr;
    for(unsigned index=0;index<count;++index){const auto& bank=banks[index];
        if(bank.Purpose==AuthoredBankPurpose::Combat&&bank.Animation==AnimationId::Dodge
            &&bank.Context.Player&&bank.Context.Class==context.Class&&bank.Context.Ranged==context.Ranged
            &&bank.HeadVariant==headVariant&&bank.Unarmed==unarmed&&ValidAuthoredBank(bank))return &bank;
    }
    return nullptr;
}
const AuthoredBank* FindAuthoredDodgeBank(const CombatAnimationContext& context,bool unarmed,int headVariant) {
    return FindAuthoredDodgeBank(AuthoredAnimationData::Banks.data(),static_cast<unsigned>(AuthoredAnimationData::Banks.size()),context,unarmed,headVariant);
}
bool AuthoredDodgeClears(const AuthoredSelection& selection,float incomingHeightFraction) {
    if(!selection||!ValidAuthoredBank(*selection.Bank)||!selection.Bank->Dodge.Present
        ||selection.Index>=selection.Bank->Count||selection.Frame!=&selection.Bank->Frames[selection.Index]
        ||!Finite(incomingHeightFraction))return false;
    const auto& clearance=selection.Bank->Dodge;
    return selection.Index>=clearance.ClearFirstFrame&&selection.Index<clearance.ClearFirstFrame+clearance.ClearFrameCount
        &&incomingHeightFraction>clearance.MaxSilhouetteHeightFraction;
}
const AuthoredBank* FindAuthoredWorldBank(const CombatAnimationContext& context,AuthoredDirection direction,
    AuthoredWorldAction action,bool unarmed,bool civilian,int headVariant) {
    if(static_cast<int>(direction)<-1||static_cast<int>(direction)>3
        ||static_cast<unsigned>(action)>static_cast<unsigned>(AuthoredWorldAction::Run)
        ||headVariant<0||headVariant>3)return nullptr;
    // A declared Any-direction bank is an intentional fallback, never an
    // inferred mirror or a substitute direction disguised as a combat action.
    for(int headPass=0;headPass<2;++headPass)for(int pass=0;pass<2;++pass)for(const auto& bank:AuthoredAnimationData::Banks) {
        if((bank.Purpose!=AuthoredBankPurpose::Locomotion&&bank.Purpose!=AuthoredBankPurpose::Social)
            ||bank.WorldAction!=action||bank.Context.Player!=context.Player||bank.Unarmed!=unarmed)continue;
        if(!AuthoredBankMatchesHead(bank,headVariant))continue;
        if(headPass==0?bank.HeadVariant!=headVariant:bank.HeadVariant!=-1)continue;
        if(pass==0?bank.Direction!=direction:bank.Direction!=AuthoredDirection::Any||direction==AuthoredDirection::Any)continue;
        if(context.Player?(bank.Context.Class!=context.Class||bank.Context.Ranged!=context.Ranged)
            :(bank.Context.Kind!=context.Kind||bank.Civilian!=civilian))continue;
        if(ValidAuthoredBank(bank))return &bank;
    }
    return nullptr;
}
const AuthoredBank* AuthoredBanks(unsigned& count) {
    count=static_cast<unsigned>(AuthoredAnimationData::Banks.size());
    return AuthoredAnimationData::Banks.data();
}
const AuthoredBank* FindCompletePlayerBody(ClassId playerClass,int headVariant,bool unarmed) {
    if(headVariant<0||headVariant>3)return nullptr;
    for(const auto& bank:AuthoredAnimationData::Banks)if(bank.Purpose==AuthoredBankPurpose::CompleteBody
        &&bank.Context.Player&&bank.Context.Class==playerClass&&bank.HeadVariant==headVariant&&bank.Unarmed==unarmed
        &&ValidAuthoredBank(bank))return &bank;
    return nullptr;
}
const AuthoredBank* FindCompletePlayerBodyTexture(const char* name) {
    if(!name)return nullptr;
    for(const auto& bank:AuthoredAnimationData::Banks)if(bank.Purpose==AuthoredBankPurpose::CompleteBody
        &&std::strcmp(bank.TextureName,name)==0&&ValidAuthoredBank(bank))return &bank;
    return nullptr;
}
const char* AuthoredBankKey(const AuthoredBank& bank) {return bank.BankName?bank.BankName:bank.TextureName;}
float AuthoredWalkStride(const AuthoredBank& bank) {
    if(bank.StrideTiles>0&&Finite(bank.StrideTiles))return bank.StrideTiles;
    if(bank.Context.Player)return bank.Context.Class==ClassId::Vampire?1.293525f:bank.Context.Class==ClassId::Werewolf?2.152215f:1.360822f;
    switch(bank.Context.Kind){case EnemyKind::Guard:return bank.Unarmed?.997451f:.990643f;
    case EnemyKind::Boss:return 2.708364f;case EnemyKind::Undead:return 1.371921f;
    case EnemyKind::Acolyte:return .969536f;case EnemyKind::Infected:return 1.348091f;
    case EnemyKind::Prisoner:return bank.Civilian?1.388942f:1.276447f;
    default:return 1.1f;}
}
AuthoredSelection SelectAuthoredWalkFrame(const AuthoredBank& bank,float cycle) {
    if(bank.WorldAction!=AuthoredWorldAction::Walk)return {};
    return SelectAuthoredLocomotionFrame(bank,cycle);
}
float AuthoredLocomotionStride(const AuthoredBank& bank) {
    if(!ValidAuthoredBank(bank)||bank.Purpose!=AuthoredBankPurpose::Locomotion)return 0;
    if(bank.WorldAction==AuthoredWorldAction::Run)return bank.StrideTiles;
    return bank.WorldAction==AuthoredWorldAction::Walk?AuthoredWalkStride(bank):0;
}
AuthoredSelection SelectAuthoredLocomotionFrame(const AuthoredBank& bank,float cycle) {
    if(!Finite(cycle)||!ValidAuthoredBank(bank)||bank.Purpose!=AuthoredBankPurpose::Locomotion
        ||(bank.WorldAction!=AuthoredWorldAction::Walk&&bank.WorldAction!=AuthoredWorldAction::Run))return {};
    if(!bank.WalkFrameCount)return SelectAuthoredFrame(bank,cycle);
    cycle=std::clamp(cycle,0.f,1.f);
    const float start=bank.WalkFirstFrame?bank.Frames[bank.WalkFirstFrame-1].EndFraction:0;
    const float end=bank.Frames[bank.WalkFirstFrame+bank.WalkFrameCount-1].EndFraction;
    // Preserve the declared individual hold durations inside the walk span.
    // The native witness reports the actual original bank interval/index.
    float progress=start+(end-start)*cycle;
    if(progress>=end&&end<1)progress=std::nextafter(end,start);
    return SelectAuthoredFrame(bank,progress);
}
AuthoredSelection SampleAuthoredDistanceLocomotionBank(const AuthoredBank& bank,double distance) {
    if(!std::isfinite(distance)||distance<0)return {};
    const float stride=AuthoredLocomotionStride(bank);if(stride<=0)return {};
    return SelectAuthoredLocomotionFrame(bank,CyclePhase(distance,stride));
}
AuthoredWorldSelection SampleAuthoredLocomotion(const CombatAnimationContext& context,
    AuthoredDirection direction,bool moving,float seconds,double distance,bool unarmed,bool civilian,int headVariant) {
    if(!Finite(seconds)||!std::isfinite(distance))return {};
    auto locate=[&](AuthoredWorldAction action,bool& mirror){
        const auto* bank=FindAuthoredWorldBank(context,direction,action,unarmed,civilian,headVariant);
        mirror=false;
        if(!bank&&direction==AuthoredDirection::West){
            bank=FindAuthoredWorldBank(context,AuthoredDirection::East,action,unarmed,civilian,headVariant);
            mirror=bank&&bank->Direction==AuthoredDirection::East;
        }
        return bank;
    };
    bool mirrored=false;
    if(!moving) {
        const auto* walk=locate(AuthoredWorldAction::Walk,mirrored);
        if(walk&&walk->RestFrame>=0) {
            // A stopped actor retains the exact facing/costume family that
            // supplied its moving poses, even if an older idle bank exists.
            const unsigned index=static_cast<unsigned>(walk->RestFrame);
            const float start=index?walk->Frames[index-1].EndFraction:0;
            const float end=walk->Frames[index].EndFraction;
            return {{walk,&walk->Frames[index],index,start,start,end},mirrored};
        }
        if(const auto* idle=locate(AuthoredWorldAction::Idle,mirrored))return {SampleAuthoredWorldBank(*idle,seconds),mirrored};
        return {};
    }
    const auto* walk=locate(AuthoredWorldAction::Walk,mirrored);if(!walk)return {};
    const float phase=distance>=0?CyclePhase(distance,AuthoredWalkStride(*walk))
        :CyclePhase(static_cast<double>(seconds)/walk->CycleSeconds,1.f);
    return {SelectAuthoredWalkFrame(*walk,phase),mirrored};
}
AuthoredWorldSelection SampleAuthoredLocomotion(const CombatAnimationContext& context,
    AuthoredDirection direction,AuthoredWorldAction action,float seconds,double distance,bool unarmed,bool civilian,int headVariant) {
    if(action==AuthoredWorldAction::Idle||action==AuthoredWorldAction::Walk)
        return SampleAuthoredLocomotion(context,direction,action==AuthoredWorldAction::Walk,seconds,distance,unarmed,civilian,headVariant);
    if(action!=AuthoredWorldAction::Run||!Finite(seconds)||!std::isfinite(distance))return {};
    auto* run=FindAuthoredWorldBank(context,direction,action,unarmed,civilian,headVariant);
    bool mirrored=false;
    if(!run&&direction==AuthoredDirection::West) {
        run=FindAuthoredWorldBank(context,AuthoredDirection::East,action,unarmed,civilian,headVariant);
        mirrored=run&&run->Direction==AuthoredDirection::East;
    }
    if(!run)return {};
    if(distance>=0)return {SampleAuthoredDistanceLocomotionBank(*run,distance),mirrored};
    return {SelectAuthoredLocomotionFrame(*run,CyclePhase(static_cast<double>(seconds)/run->CycleSeconds,1.f)),mirrored};
}
bool AuthoredRunIntent(bool held,float magnitude) {
    return held||(Finite(magnitude)&&magnitude>=.85f);
}
AuthoredTraversalDecision ResolveAuthoredTraversal(const AuthoredBank* banks,unsigned count,
    const CombatAnimationContext& context,AuthoredDirection direction,const AuthoredTraversalIntent& intent,
    bool unarmed,int headVariant) {
    AuthoredTraversalDecision result{};
    result.RunRequested=intent.MoveRequested&&AuthoredRunIntent(intent.RunHeld,intent.StickMagnitude);
    result.MissingRun=result.RunRequested;
    if(result.RunRequested)result.Unavailable=AuthoredRunUnavailable::InvalidIdentity;
    if(!banks||!context.Player||headVariant<0||headVariant>3
        ||static_cast<int>(direction)<0||static_cast<int>(direction)>3)return result;
    auto exact=[&](AuthoredWorldAction action,bool& mirror)->const AuthoredBank* {
        mirror=false;
        for(int pass=0;pass<(direction==AuthoredDirection::West?2:1);++pass) {
            const auto facing=pass?AuthoredDirection::East:direction;
            for(unsigned i=0;i<count;++i) {
                const auto& bank=banks[i];
                if(bank.Purpose!=AuthoredBankPurpose::Locomotion||bank.WorldAction!=action
                    ||bank.Direction!=facing||!bank.Context.Player||bank.Context.Class!=context.Class
                    ||bank.Context.Ranged!=context.Ranged||bank.HeadVariant!=headVariant
                    ||bank.Unarmed!=unarmed||bank.Civilian||!bank.RetainSourceHead0)continue;
                if(ValidAuthoredBank(bank)){mirror=pass!=0;return &bank;}
            }
        }
        return nullptr;
    };
    bool walkMirror=false,runMirror=false;
    const auto* walk=exact(AuthoredWorldAction::Walk,walkMirror);
    const auto* run=exact(AuthoredWorldAction::Run,runMirror);
    if(walk&&walk->RestFrame>=0) {
        const unsigned index=static_cast<unsigned>(walk->RestFrame);
        const float start=index?walk->Frames[index-1].EndFraction:0;
        result.Rest={{walk,&walk->Frames[index],index,start,start,walk->Frames[index].EndFraction},walkMirror};
    }
    result.RunAvailable=run&&static_cast<bool>(result.Rest);
    result.Unavailable=!result.RunRequested||result.RunAvailable?AuthoredRunUnavailable::None
        :!run?AuthoredRunUnavailable::MissingRunBank:AuthoredRunUnavailable::MissingCanonicalRest;
    if(!intent.MoveRequested)return result;
    result.MissingRun=result.RunRequested&&!result.RunAvailable;
    result.Action=result.RunRequested&&result.RunAvailable?AuthoredWorldAction::Run:AuthoredWorldAction::Walk;
    result.MovingBank=result.Action==AuthoredWorldAction::Run?run:walk;
    result.Mirrored=result.Action==AuthoredWorldAction::Run?runMirror:walkMirror;
    result.SpeedScale=result.Action==AuthoredWorldAction::Run?1.6f:1.f;
    return result;
}
AuthoredTraversalDecision ResolveAuthoredTraversal(const CombatAnimationContext& context,
    AuthoredDirection direction,const AuthoredTraversalIntent& intent,bool unarmed,int headVariant) {
    unsigned count=0;const auto* banks=AuthoredBanks(count);
    return ResolveAuthoredTraversal(banks,count,context,direction,intent,unarmed,headVariant);
}
AuthoredWorldSelection AdvanceAuthoredTraversal(const AuthoredTraversalDecision& decision,
    AuthoredTraversalState& state,bool acceptedMotion,double distance) {
    if(!std::isfinite(distance)||distance<0)return {};
    if(decision.MovingBank&&decision.Action!=decision.MovingBank->WorldAction)return {};
    const bool moving=acceptedMotion&&decision.Action!=AuthoredWorldAction::Idle&&decision.MovingBank;
    if(!moving) {
        state.ActiveBank=nullptr;state.WasMoving=false;state.HasDistance=true;
        state.OriginDistance=state.LastDistance=distance;
        return decision.Rest;
    }
    if(!state.WasMoving||state.ActiveBank!=decision.MovingBank||state.Mirrored!=decision.Mirrored
        ||!state.HasDistance||distance<state.LastDistance) {
        state.OriginDistance=state.HasDistance&&distance>=state.LastDistance?state.LastDistance:distance;
    }
    state.ActiveBank=decision.MovingBank;state.Mirrored=decision.Mirrored;
    state.WasMoving=true;state.HasDistance=true;state.LastDistance=distance;
    return {SampleAuthoredDistanceLocomotionBank(*decision.MovingBank,distance-state.OriginDistance),decision.Mirrored};
}
AuthoredSelection SelectAuthoredFrame(const AuthoredBank& bank,float p) {
    if(!Finite(p)||!ValidAuthoredBank(bank))return {};
    p=std::clamp(p,0.f,1.f);float start=0;
    for(unsigned i=0;i<bank.Count;++i) {
        const auto& frame=bank.Frames[i];
        if(p<frame.EndFraction||i+1==bank.Count)return {&bank,&frame,i,p,start,frame.EndFraction};
        start=frame.EndFraction;
    }
    return {};
}
AuthoredSelection SampleAuthoredCombat(AnimationId id,const CombatAnimationContext& context,float elapsed,bool unarmed,bool reduced,int headVariant) {
    const auto* bank=FindAuthoredBank(id,context,unarmed,headVariant);
    if(!bank||!Finite(elapsed))return {};
    const auto clip=GetCombatClip(id,context,reduced);
    return clip.Duration>0?SelectAuthoredFrame(*bank,elapsed/clip.Duration):AuthoredSelection{};
}
AuthoredSelection SampleAuthoredWorld(const CombatAnimationContext& context,AuthoredDirection direction,
    AuthoredWorldAction action,float seconds,bool unarmed,bool civilian,int headVariant) {
    if(!Finite(seconds))return {};
    const auto* bank=FindAuthoredWorldBank(context,direction,action,unarmed,civilian,headVariant);if(!bank)return {};
    return SampleAuthoredWorldBank(*bank,seconds);
}
AuthoredSelection SampleAuthoredWorldBank(const AuthoredBank& bank,float seconds) {
    if(!Finite(seconds)||!ValidAuthoredBank(bank)
        ||(bank.Purpose!=AuthoredBankPurpose::Locomotion&&bank.Purpose!=AuthoredBankPurpose::Social))return {};
    float progress=seconds/bank.CycleSeconds;
    if(bank.Looping){progress=std::fmod(progress,1.f);if(progress<0)progress+=1.f;}
    else progress=std::clamp(progress,0.f,1.f);
    return bank.Purpose==AuthoredBankPurpose::Locomotion
        &&(bank.WorldAction==AuthoredWorldAction::Walk||bank.WorldAction==AuthoredWorldAction::Run)
        ?SelectAuthoredLocomotionFrame(bank,progress):SelectAuthoredFrame(bank,progress);
}
CombatMotion AuthoredWorldMotion(const AuthoredSelection& selection) {
    CombatMotion motion;if(!selection)return motion;
    motion.Cell=motion.NextCell=static_cast<int>(selection.Index);motion.PoseBlend=0;motion.Rig=CombatRig{};
    return motion;
}
bool AuthoredCombatMirrored(const AuthoredBank& bank) {
    return bank.Purpose==AuthoredBankPurpose::Combat
        &&(bank.Context.Player?bank.Direction==AuthoredDirection::West:bank.Direction==AuthoredDirection::East);
}
CombatMotion SampleAuthoredMotion(const AuthoredSelection& selection,AnimationId id,const CombatAnimationContext& context,float elapsed,bool reduced) {
    if(!selection||!Finite(elapsed))return {};
    const auto clip=GetCombatClip(id,context,reduced),normal=GetCombatClip(id,context,false);
    const float progress=clip.Duration>0?std::clamp(elapsed/clip.Duration,0.f,1.f):0.f;
    auto motion=SampleCombatAnimation(id,context,progress*normal.Duration,false);
    if(!context.Player&&context.Kind==EnemyKind::Boss&&id!=AnimationId::BossFist) {
        // These complete action drawings already carry the crouch, raised
        // arms, recoil and collapse. Keep their painted soles rooted; adding
        // the former rig's bob would lift a planted foot/floor knuckle.
        motion.LocalX=motion.LocalY=motion.Travel=0;
    }
    if(id==AnimationId::BossSlam&&!context.Player&&context.Kind==EnemyKind::Boss) {
        // Floor debris begins when the painted knuckles actually land. The
        // generic projectile timeline would emit it during arm descent and
        // make it disappear at impact, before this floor-contact drawing.
        motion.EffectProgress=std::clamp((progress-normal.Impact)/std::max(.0001f,normal.RecoveryEnd-normal.Impact),0.f,1.f);
        motion.EffectWeight=progress>=normal.Impact&&progress<normal.RecoveryEnd?1.f:0.f;
    }
    if(context.Player&&!context.Ranged
        &&(id==AnimationId::DaggerSlash||id==AnimationId::AxeChop||id==AnimationId::StaffStrike)) {
        // This slash is drawn on the target, not along the weapon trajectory.
        // A windup drawing must not hit the target before its painted contact.
        const auto impactPose=SelectAuthoredFrame(*selection.Bank,normal.Impact);
        const bool contactDrawing=impactPose&&selection.Frame==impactPose.Frame&&selection.Frame->HasWeaponContact;
        motion.EffectProgress=std::clamp((progress-normal.Impact)/std::max(.0001f,normal.ImpactEnd-normal.Impact),0.f,1.f);
        motion.EffectWeight=contactDrawing&&progress>=normal.Impact&&progress<normal.ImpactEnd?1.f:0.f;
    }
    if(id==AnimationId::Drink&&selection.Frame->Drink.Present) {
        // The authored body already carries the raise, sip and lowering.
        // A legacy drinking bob would lift its planted soles off the floor.
        motion.LocalX=motion.LocalY=motion.Travel=0;
    }
    if(IsMeleeAnimation(id,context)) {
        // A complete contact drawing has no changing limb geometry. Hold its
        // whole-actor offset at the declared impact, then ease out to recovery.
        const auto contact=SampleCombatAnimation(id,context,normal.Impact*normal.Duration,false);
        auto ease=[](float value){value=std::clamp(value,0.f,1.f);return value*value*(3.f-2.f*value);};
        const float fit=progress<normal.Impact
            ?ease((progress-normal.ApproachEnd)/std::max(.0001f,normal.Impact-normal.ApproachEnd))
            :progress<=normal.ImpactEnd?1.f
            :1.f-ease((progress-normal.ImpactEnd)/std::max(.0001f,normal.RecoveryEnd-normal.ImpactEnd));
        motion.LocalX+=(contact.LocalX-motion.LocalX)*fit;
        motion.LocalY+=(contact.LocalY-motion.LocalY)*fit;
    }
    motion.Cell=static_cast<int>(selection.Index);motion.NextCell=motion.Cell;motion.PoseBlend=0;motion.Rig=CombatRig{};
    if(reduced){motion.CameraImpulse=0;motion.TargetRecoil*=.2f;}
    return motion;
}
CombatVertex AuthoredBodyPoint(const AuthoredFrame& f,float sx,float sy,float x,float y,float h,float width,bool flip) {
    const float scale=h/f.Sprite.ReferenceHeight;
    return {x+(sx-f.Sprite.AnchorX)*scale*width*(flip?-1.f:1.f),y+(sy-f.Sprite.AnchorY)*scale};
}
AuthoredDrinkProjection ProjectAuthoredDrink(const AuthoredSelection& selection,float x,float y,float height,bool flip) {
    AuthoredDrinkProjection result;
    if(!selection||!Finite(x)||!Finite(y)||!Finite(height)||height<=0||!ValidAuthoredBank(*selection.Bank)
        ||selection.Index>=selection.Bank->Count||selection.Frame!=&selection.Bank->Frames[selection.Index]||!selection.Frame->Drink.Present)return result;
    const auto& f=*selection.Frame;const auto& d=f.Drink;
    result.Mouth=AuthoredBodyPoint(f,d.Mouth.X,d.Mouth.Y,x,y,height,1.f,flip);
    result.Grip=AuthoredBodyPoint(f,d.Grip.X,d.Grip.Y,x,y,height,1.f,flip);
    if(d.LipVisible)result.BottleLip=AuthoredBodyPoint(f,d.BottleLip.X,d.BottleLip.Y,x,y,height,1.f,flip);
    if(d.BottleVisible) {
        const auto a=AuthoredBodyPoint(f,static_cast<float>(d.BottleBounds.Left),static_cast<float>(d.BottleBounds.Top),x,y,height,1.f,flip);
        const auto b=AuthoredBodyPoint(f,static_cast<float>(d.BottleBounds.Right),static_cast<float>(d.BottleBounds.Bottom),x,y,height,1.f,flip);
        result.BottleMin={std::min(a.X,b.X),std::min(a.Y,b.Y)};result.BottleMax={std::max(a.X,b.X),std::max(a.Y,b.Y)};
    }
    result.HeadHeight=f.Appearance.HeadHeight*height/f.Sprite.ReferenceHeight;result.Valid=true;result.Contact=d.Contact;
    result.LipVisible=d.LipVisible;result.BottleVisible=d.BottleVisible;return result;
}
CombatVertex AuthoredHeadPoint(const AuthoredFrame& f,const AppearanceHeadFrame& head,float sx,float sy,
                              float x,float y,float height,float width,bool flip) {
    const float scale=f.Appearance.HeadHeight/head.ReferenceHeight;
    const float angle=f.Appearance.RotationDegrees*.017453292519943295f;
    const float dx=(sx-head.NeckX)*scale,dy=(sy-head.NeckY)*scale;
    return AuthoredBodyPoint(f,f.Appearance.NeckX+dx*std::cos(angle)-dy*std::sin(angle),
        f.Appearance.NeckY+dx*std::sin(angle)+dy*std::cos(angle),x,y,height,width,flip);
}
CombatStageContact ResolveAuthoredStageContact(const CombatStageLayout& stage,const CombatStageActor& actor,
    const CombatStageActor& target,AnimationId id,const AuthoredFrame& frame,const CombatMotion& motion,bool mirrored) {
    CombatStageContact c;c.ActorContactFoot=actor.Foot;c.Ground={target.Foot.X,stage.FloorY};
    c.AttackScale=actor.GeometryScale;c.TargetScale=target.GeometryScale;
    const bool boss=!target.Context.Player&&target.Context.Kind==EnemyKind::Boss;
    const float side=actor.Context.Player?-1.f:1.f;
    c.TargetHit={target.Foot.X+side*target.Height*(boss?.18f:.08f),target.Foot.Y-target.Height*.54f};
    if(id==AnimationId::BossSlam&&!actor.Context.Player&&actor.Context.Kind==EnemyKind::Boss&&frame.HasWeaponContact) {
        // A slam lands on stone beside the boss, not on the victim's torso.
        // Use the same rigid source transform as its actual painted knuckle;
        // the separate torso wound remains available to the blood renderer.
        const auto paint=AuthoredBodyPoint(frame,frame.WeaponContact.X,frame.WeaponContact.Y,
            actor.Foot.X+motion.LocalX*actor.MotionHeight,actor.Foot.Y-motion.LocalY*actor.MotionHeight,
            actor.Height,1.f,mirrored);
        c.Ground={paint.X,paint.Y};c.Painted=true;return c;
    }
    if(!IsMeleeAnimation(id,actor.Context)||!frame.HasWeaponContact)return c;
    const auto paint=AuthoredBodyPoint(frame,frame.WeaponContact.X,frame.WeaponContact.Y,actor.Foot.X,actor.Foot.Y,actor.Height,1.f,mirrored);
    const float dx=paint.X-actor.Foot.X,dy=paint.Y-actor.Foot.Y;
    c.TargetHit.Y=actor.Foot.Y-motion.LocalY*actor.MotionHeight+dy;
    c.ActorContactFoot.X=c.TargetHit.X-dx-motion.LocalX*actor.MotionHeight;c.Painted=true;
    return c;
}
} // namespace Malediction
