#include "MaledictionGame.h"
#include "AuthoredAnimation.h"
#include "CombatStageLayout.h"

bool AMaledictionHUD::SmokeCheckSlamGroundDraw(const FCombatRenderWitness& Draw,
    const Malediction::CombatAnimationContext& Context,bool Reduced,float& MaxGroundError) const
{
    using namespace Malediction;
    const auto* Bank=FindAuthoredBank(AnimationId::BossSlam,Context,false);
    const auto Clip=GetCombatClip(AnimationId::BossSlam,Context,Reduced);
    const auto Impact=Bank?SelectAuthoredFrame(*Bank,Clip.Impact):AuthoredSelection{};
    if(!Impact||!Impact.Frame->HasWeaponContact||!Draw.Authored||!Draw.AuthoredWeaponContact||!Draw.PaintedContact
        ||Draw.AuthoredFrameIndex!=static_cast<int>(Impact.Index)||Draw.AuthoredBankName!=UTF8_TO_TCHAR(AuthoredBankKey(*Bank))
        ||Draw.AuthoredTexture!=UTF8_TO_TCHAR(Bank->TextureName)||Draw.AuthoredMirrored!=AuthoredCombatMirrored(*Bank))return false;
    const auto& Source=Impact.Frame->Sprite;const auto Knuckle=Impact.Frame->WeaponContact;
    if(Source.ReferenceHeight<=0||Draw.AuthoredHeight<=0||Draw.TargetHeight<=0)return false;
    // Independent source arithmetic: do not compare two fields populated from
    // the same Contact.Ground value and call that a source-contact proof.
    const double Scale=Draw.AuthoredHeight/Source.ReferenceHeight;
    const FVector2D Expected(Draw.AuthoredFootX+(Knuckle.X-Source.AnchorX)*Scale*(Draw.AuthoredMirrored?-1:1),
                             Draw.AuthoredFootY+(Knuckle.Y-Source.AnchorY)*Scale);
    const float GroundError=FVector2D::Distance(Expected,FVector2D(Draw.GroundContactX,Draw.GroundContactY));
    const float EffectError=FVector2D::Distance(Expected,FVector2D(Draw.EffectToX,Draw.EffectToY));
    const float PaintError=FVector2D::Distance(Expected,FVector2D(Draw.MaterialX,Draw.MaterialY));
    MaxGroundError=FMath::Max(MaxGroundError,FMath::Max(GroundError,FMath::Max(EffectError,PaintError)));
    const auto Stage=MakeCombatStageLayout(Draw.BossArena);const auto Boss=MakeCombatActor(Stage,Context);
    const auto Victim=MakeCombatActor(Stage,{Context.Class,Context.Kind,true,false});
    const FVector2D ExpectedTorso(Victim.Foot.X+Victim.Height*.08f,Victim.Foot.Y-Victim.Height*.54f);
    const bool FloorSource=Knuckle.Y>=Source.AnchorY-Source.ReferenceHeight*.04f&&Knuckle.Y<=Source.AnchorY+Source.ReferenceHeight*.01f;
    bool Correct=FloorSource&&GroundError<.1f&&EffectError<.1f&&PaintError<.1f
        &&FMath::Abs(Draw.AuthoredFootX-Boss.Foot.X)<.1f&&FMath::Abs(Draw.AuthoredFootY-Stage.FloorY)<.1f
        &&FMath::Abs(Draw.AuthoredHeight-Stage.BossHeight)<.1f&&FMath::Abs(Expected.Y-Stage.FloorY)<Draw.AuthoredHeight*.04f
        &&FMath::Abs(Draw.TargetHeight-Victim.Height)<.1f
        &&FVector2D::Distance(ExpectedTorso,FVector2D(Draw.ContactTargetX,Draw.ContactTargetY))<.1f
        &&FVector2D::Distance(Expected,ExpectedTorso)>Draw.TargetHeight*.30f;
    if(Draw.BloodParticleCount>0)Correct&=FVector2D::Distance(ExpectedTorso,FVector2D(Draw.BloodOriginX,Draw.BloodOriginY))<.1f
        &&FMath::Abs(Draw.BloodGroundY-Victim.Foot.Y)<.1f;
    return Correct;
}
