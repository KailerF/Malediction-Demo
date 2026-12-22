#include "MaledictionGame.h"
#include "AuthoredAnimation.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

TSharedPtr<FJsonObject> AMaledictionHUD::SmokeCheckAuthoredDrink(const TArray<TSharedPtr<FJsonValue>>& Frames,
    const FString& Label,const Malediction::CombatAnimationContext& Context,bool Unarmed,bool Reduced,Malediction::ActionId Action,int HeadVariant)
{
    using namespace Malediction;
    const auto* Bank=FindAuthoredBank(AnimationId::Drink,Context,Unarmed,HeadVariant);
    const auto Clip=GetCombatClip(AnimationId::Drink,Context,Reduced);
    bool Exact=Bank&&Bank->HeadVariant==HeadVariant&&AuthoredRetainsSourceHead(*Bank,HeadVariant)
        &&(Action==ActionId::HealingDraught||Action==ActionId::ResourceTonic);
    int Samples=0,ImpactSamples=0;TSet<int> Keys,SipKeys;double MaxError=0,MaxGap=0,MaxBottleRatio=0;
    for(const auto& Value:Frames) {
        const auto Frame=Value->AsObject();const TSharedPtr<FJsonObject>* Capture=nullptr;const TSharedPtr<FJsonObject>* Witness=nullptr;
        if(!Frame->TryGetObjectField(TEXT("capturedDraw"),Capture)||!(*Capture)->TryGetObjectField(TEXT("renderWitness"),Witness)){Exact=false;continue;}
        const auto& W=*Witness;
        Exact&=(*Capture)->GetBoolField(TEXT("sameRequestedDraw"))&&(*Capture)->GetBoolField(TEXT("pngExists"));
        if(W->GetStringField(TEXT("type"))!=UTF8_TO_TCHAR(AnimationName(AnimationId::Drink))||W->GetNumberField(TEXT("actor"))>=0)continue;
        const float P=static_cast<float>(W->GetNumberField(TEXT("progress")));
        if(P<=.02f||P>=.98f)continue;
        const auto SelectedDrink=Bank?SelectAuthoredFrame(*Bank,P):AuthoredSelection{};
        if(!SelectedDrink){Exact=false;continue;}++Samples;Keys.Add(static_cast<int>(SelectedDrink.Index));
        Exact&=W->GetBoolField(TEXT("authored"))&&W->GetBoolField(TEXT("authoredDrink"))&&W->GetBoolField(TEXT("authoredMaterial"))
            &&W->GetStringField(TEXT("authoredBankName"))==UTF8_TO_TCHAR(AuthoredBankKey(*Bank))
            &&W->GetStringField(TEXT("authoredTexture"))==UTF8_TO_TCHAR(Bank->TextureName)
            &&W->GetIntegerField(TEXT("authoredFrameIndex"))==static_cast<int>(SelectedDrink.Index)
            &&W->GetIntegerField(TEXT("authoredHeadVariant"))==HeadVariant&&W->GetIntegerField(TEXT("authoredBankHeadVariant"))==HeadVariant
            &&W->GetBoolField(TEXT("authoredRetainedHead"))&&W->GetIntegerField(TEXT("authoredHeadTriangles"))==0
            &&W->GetIntegerField(TEXT("authoredBodyTriangles"))==2*static_cast<int>(AuthoredSourcePatchCount(*SelectedDrink.Frame))
            &&W->GetBoolField(TEXT("authoredZeroDeformation"))&&W->GetBoolField(TEXT("authoredZeroBlend"))
            &&W->GetNumberField(TEXT("sampledPoseBlend"))==0&&W->GetIntegerField(TEXT("cell"))==W->GetIntegerField(TEXT("nextCell"))
            &&!W->GetBoolField(TEXT("heldItem"))&&!W->GetBoolField(TEXT("heldPose"))&&W->GetIntegerField(TEXT("heldTriangles"))==0;
        const bool Mirror=AuthoredCombatMirrored(*Bank);Exact&=W->GetBoolField(TEXT("authoredMirrored"))==Mirror;
        const double Height=W->GetNumberField(TEXT("authoredHeight")),X=W->GetNumberField(TEXT("authoredFootX")),Y=W->GetNumberField(TEXT("authoredFootY"));
        const auto& Source=SelectedDrink.Frame->Sprite;const auto& D=SelectedDrink.Frame->Drink;
        const double Scale=Height/Source.ReferenceHeight;
        // Independent literal projection of the actual selected source art.
        // No old CombatHeldPose, StagePaintPoint, or self-comparison of two
        // values generated from a legacy hand/head pair is accepted here.
        auto PX=[&](double V){return X+(V-Source.AnchorX)*Scale*(Mirror?-1:1);};
        auto PY=[&](double V){return Y+(V-Source.AnchorY)*Scale;};
        auto Compare=[&](const TCHAR* Name,double Expected){const double Error=FMath::Abs(W->GetNumberField(Name)-Expected);MaxError=FMath::Max(MaxError,Error);Exact&=FMath::IsFinite(Error)&&Error<.01;};
        Compare(TEXT("authoredDrinkMouthX"),PX(D.Mouth.X));Compare(TEXT("authoredDrinkMouthY"),PY(D.Mouth.Y));
        Compare(TEXT("authoredDrinkGripX"),PX(D.Grip.X));Compare(TEXT("authoredDrinkGripY"),PY(D.Grip.Y));
        Compare(TEXT("authoredDrinkLipX"),D.LipVisible?PX(D.BottleLip.X):0);Compare(TEXT("authoredDrinkLipY"),D.LipVisible?PY(D.BottleLip.Y):0);
        Compare(TEXT("authoredDrinkBottleLeft"),D.BottleVisible?FMath::Min(PX(D.BottleBounds.Left),PX(D.BottleBounds.Right)):0);
        Compare(TEXT("authoredDrinkBottleRight"),D.BottleVisible?FMath::Max(PX(D.BottleBounds.Left),PX(D.BottleBounds.Right)):0);
        Compare(TEXT("authoredDrinkBottleTop"),D.BottleVisible?PY(D.BottleBounds.Top):0);Compare(TEXT("authoredDrinkBottleBottom"),D.BottleVisible?PY(D.BottleBounds.Bottom):0);
        const double HeadHeight=SelectedDrink.Frame->Appearance.HeadHeight*Scale;Compare(TEXT("authoredDrinkHeadHeight"),HeadHeight);
        const double BottleLongest=FMath::Max(D.BottleBounds.Width(),D.BottleBounds.Height())*Scale;
        if(D.BottleVisible)MaxBottleRatio=FMath::Max(MaxBottleRatio,BottleLongest/HeadHeight);
        Exact&=Height>0&&FMath::IsFinite(Scale)&&(!D.Contact||BottleLongest>=HeadHeight*.20)&&BottleLongest<=HeadHeight*1.2;
        Exact&=W->GetBoolField(TEXT("authoredDrinkContact"))==D.Contact&&W->GetBoolField(TEXT("authoredDrinkLipVisible"))==D.LipVisible;
        Exact&=W->GetBoolField(TEXT("authoredDrinkBottleVisible"))==D.BottleVisible;
        if(P>=Clip.Impact&&P<=Clip.ImpactEnd) {
            if(D.Contact)SipKeys.Add(static_cast<int>(SelectedDrink.Index));
            ++ImpactSamples;const double Gap=FMath::Sqrt(FMath::Square(PX(D.Mouth.X)-PX(D.BottleLip.X))+FMath::Square(PY(D.Mouth.Y)-PY(D.BottleLip.Y)));
            MaxGap=FMath::Max(MaxGap,Gap);Exact&=D.Contact&&D.LipVisible&&D.BottleVisible&&FMath::IsFinite(Gap)&&Gap<=FMath::Max(2.,SelectedDrink.Frame->Appearance.HeadHeight*.06)*Scale+.01;
        }
    }
    const bool Passed=Exact&&Samples>=6&&Keys.Num()>=4&&ImpactSamples>=2&&SipKeys.Num()>=2;
    SmokeCheck(Passed,Label+TEXT(": exact captured whole-body drink keys retain the selected attached head and a proportionate painted vial at the real mouth, with no legacy held overlay"));
    auto R=MakeShared<FJsonObject>();R->SetBoolField(TEXT("exactCapturedDraw"),true);R->SetBoolField(TEXT("structuralPassed"),Passed);
    R->SetStringField(TEXT("sourceBank"),Bank?UTF8_TO_TCHAR(AuthoredBankKey(*Bank)):TEXT("MISSING"));R->SetNumberField(TEXT("headVariant"),HeadVariant);R->SetBoolField(TEXT("unarmed"),Unarmed);
    R->SetNumberField(TEXT("samples"),Samples);R->SetNumberField(TEXT("distinctPaintedKeys"),Keys.Num());R->SetNumberField(TEXT("contactKeys"),SipKeys.Num());R->SetNumberField(TEXT("impactSamples"),ImpactSamples);
    R->SetNumberField(TEXT("maxSourceProjectionError"),MaxError);R->SetNumberField(TEXT("maxNativeLipGap"),MaxGap);R->SetNumberField(TEXT("maxBottleToHeadRatio"),MaxBottleRatio);
    R->SetBoolField(TEXT("actionSpecificAuthoredSequence"),true);R->SetBoolField(TEXT("temporalVisualAcceptance"),false);
    R->SetStringField(TEXT("visualReviewRequired"),TEXT("Review actual captured arm identity, grip, swallow timing, body/head connection, vial scale and animation quality; matching metadata alone does not establish acceptance."));
    return R;
}
