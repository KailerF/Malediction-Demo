#include "MaledictionGame.h"
#include "AtlasLayout.h"
#include "MapArtLayout.h"
#include "LocalMinimapLayout.h"
#include "CombatBlood.h"
#include "CombatStageLayout.h"
#include "CombatHudLayout.h"
#include "CombatHeldPropLayout.h"
#include "WorldAnimation.h"
#include "WorldPresentationLayout.h"
#include "WorldInteriorCutaway.h"
#include "WorldFixtureLayout.h"
#include "WorldFurnitureFootprint.h"
#include "WorldGroundDressingLayout.h"
#include "WorldProjection.h"
#include "WorldActorSpriteLayout.h"
#include "VisualTextureLayout.h"
#include "AppearanceModel.h"
#include "AppearanceFurLayout.h"
#include "AppearanceLayout.h"
#include "AppearanceBodyLayout.h"
#include "AuthoredAnimation.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "RenderResource.h"
#include "GlobalRenderResources.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

using namespace Malediction;
static bool AuthoredTexturePlaceholder(const UTexture2D* Texture) {
#if WITH_EDITOR
    return Texture&&Texture->IsDefaultTexture();
#else
    return false; // Cooked textures still require exact dimensions and resident RHI below.
#endif
}
static FString U(const std::string& V) {return UTF8_TO_TCHAR(V.c_str());}
struct FAuthoredWorldPaint {AuthoredSelection Pose;bool Flip=false;};
static FAuthoredWorldPaint PaintedWorldPose(const CombatAnimationContext& Context,int Facing,
    AuthoredWorldAction Action,float Seconds,bool Unarmed=false,bool Civilian=false,double Travel=-1,int HeadVariant=0)
{
    if(Action==AuthoredWorldAction::Walk||Action==AuthoredWorldAction::Idle) {
        const auto Selection=SampleAuthoredLocomotion(Context,static_cast<AuthoredDirection>(Facing),Action==AuthoredWorldAction::Walk,Seconds,Travel,Unarmed,Civilian,HeadVariant);
        return {Selection.Pose,Selection.Mirrored};
    }
    auto Pose=SampleAuthoredWorld(Context,static_cast<AuthoredDirection>(Facing),Action,Seconds,Unarmed,Civilian,HeadVariant);
    bool Flip=false;
    // Mirroring preserves the complete drawn pose. Missing north/south banks
    // remain an explicit unconverted direction rather than mislabeled art.
    if(!Pose&&Facing==3){Pose=SampleAuthoredWorld(Context,AuthoredDirection::East,Action,Seconds,Unarmed,Civilian,HeadVariant);Flip=static_cast<bool>(Pose);}
    return {Pose,Flip};
}

static AuthoredWorldAction PaintedSocialAction(SocialAction Action)
{
    switch(Action){case SocialAction::Talk:return AuthoredWorldAction::Talk;
    case SocialAction::DealCards:return AuthoredWorldAction::DealCards;
    case SocialAction::Laugh:return AuthoredWorldAction::Laugh;
    case SocialAction::Drink:return AuthoredWorldAction::Drink;
    case SocialAction::Pray:return AuthoredWorldAction::Pray;
    default:return AuthoredWorldAction::Idle;}
}
static FString U(const char* V) {return UTF8_TO_TCHAR(V);}
static const FLinearColor Gold(.65f,.43f,.21f,1), Ivory(.85f,.81f,.70f,1), Muted(.43f,.45f,.45f,1), Crimson(.48f,.055f,.065f,1);
static float ClassHeightScale(int Class) {return Class==0?.95f:Class==1?1.04f:.88f;}
static FLinearColor ClassInk(int Class) {return Class==0?FLinearColor(.64f,.04f,.10f,1):Class==1?FLinearColor(.88f,.37f,.045f,1):FLinearColor(.12f,.61f,.39f,1);}

void AMaledictionHUD::R(float X,float Y,float W,float H,FLinearColor Color)
{
    if(W<=0||H<=0||Color.A<=0)return;
    // Even fades and muted surfaces sample painted stone; no white texture or
    // untextured shape is used as presentation artwork.
    const auto* Rect=FindVisualTextureRect("ui_chrome_atlas",0);
    UTexture2D* Texture=Textures.FindRef(TEXT("ui_chrome_atlas"));
    if(!Rect||!Texture)return;
    const float RW=static_cast<float>(Rect->Right-Rect->Left),RH=static_cast<float>(Rect->Bottom-Rect->Top);
    PictureRegion(TEXT("ui_chrome_atlas"),X,Y,W,H,(Rect->Left+RW*.3f)/Texture->GetSizeX(),(Rect->Top+RH*.3f)/Texture->GetSizeY(),RW*.4f/Texture->GetSizeX(),RH*.4f/Texture->GetSizeY(),Color);
}
void AMaledictionHUD::Disc(float X,float Y,float Radius,FLinearColor Color,bool Soft)
{Oval(X,Y,Radius,Radius,Color,Soft);}
void AMaledictionHUD::Oval(float X,float Y,float RadiusX,float RadiusY,FLinearColor Color,bool Soft)
{
    if(RadiusX<=0||RadiusY<=0)return;
    const bool Shadow=Color.R+Color.G+Color.B<.08f;
    Art(TEXT("ui_items_vfx_atlas"),Shadow?12:Soft?10:11,X-RadiusX,Y-RadiusY,RadiusX*2,RadiusY*2,Shadow?FLinearColor(1,1,1,Color.A):Color);
}
void AMaledictionHUD::Picture(const FString& Name,float X,float Y,float W,float H,FLinearColor Tint)
{
    PictureRegion(Name,X,Y,W,H,0,0,1,1,Tint);
}
void AMaledictionHUD::PictureRegion(const FString& Name,float X,float Y,float W,float H,float U,float V,float UW,float VH,FLinearColor Tint)
{
    if(UTexture2D* Texture=Textures.FindRef(FName(*Name)))
        if(Texture->GetResource()&&Texture->GetResource()->TextureRHI.IsValid()) {DrawTexture(Texture,OX+X*S,OY+Y*S,W*S,H*S,U,V,UW,VH,Tint,BLEND_Translucent);++TexturedVisualCount;}
}
void AMaledictionHUD::Art(const FString& Name,int Cell,float X,float Y,float W,float H,FLinearColor Tint,float Rotation,bool Fit)
{
    const auto* Rect=FindVisualTextureRect(TCHAR_TO_UTF8(*Name),Cell);
    UTexture2D* Texture=Textures.FindRef(FName(*Name));
    if(!Rect||!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid()||W<=0||H<=0||Tint.A<=0)return;
    const float RW=static_cast<float>(Rect->Right-Rect->Left),RH=static_cast<float>(Rect->Bottom-Rect->Top);
    if(Fit) {const float Ratio=FMath::Min(W/RW,H/RH);const float NW=RW*Ratio,NH=RH*Ratio;X+=(W-NW)*.5f;Y+=(H-NH)*.5f;W=NW;H=NH;}
    DrawTexture(Texture,OX+X*S,OY+Y*S,W*S,H*S,(Rect->Left+.1f)/Texture->GetSizeX(),(Rect->Top+.1f)/Texture->GetSizeY(),(RW-.2f)/Texture->GetSizeX(),(RH-.2f)/Texture->GetSizeY(),Tint,BLEND_Translucent,1,false,Rotation,FVector2D(.5,.5));
    ++TexturedVisualCount;
}
void AMaledictionHUD::Nine(const FString& Name,int Cell,float X,float Y,float W,float H,float Border,FLinearColor Tint,bool FrameOnly)
{
    const auto* Rect=FindVisualTextureRect(TCHAR_TO_UTF8(*Name),Cell);UTexture2D* Texture=Textures.FindRef(FName(*Name));if(!Rect||!Texture||W<=0||H<=0)return;
    const float RW=static_cast<float>(Rect->Right-Rect->Left),RH=static_cast<float>(Rect->Bottom-Rect->Top);
    const float BX=FMath::Min(RW*.22f,45.f),BY=FMath::Min(RH*.25f,45.f),B=FMath::Min(Border,FMath::Min(W,H)*.35f);
    const float PX[]={X,X+B,X+W-B,X+W},PY[]={Y,Y+B,Y+H-B,Y+H};
    const float UX[]={static_cast<float>(Rect->Left),Rect->Left+BX,Rect->Right-BX,static_cast<float>(Rect->Right)},VY[]={static_cast<float>(Rect->Top),Rect->Top+BY,Rect->Bottom-BY,static_cast<float>(Rect->Bottom)};
    for(int J=0;J<3;++J)for(int I=0;I<3;++I)if(!FrameOnly||I!=1||J!=1) {
        FLinearColor PatchTint=Tint;
        if(Name==TEXT("ui_chrome_atlas")&&Cell==0&&I==1&&J==1) {
            PatchTint.R*=.22f;PatchTint.G*=.22f;PatchTint.B*=.22f;
            // Keep the painted stone's pixel aspect. Stretching the square
            // center into a long HUD strip turns its grain into bright lines.
            const float PixelScale=.70f,SourceW=UX[2]-UX[1],SourceH=VY[2]-VY[1];
            const float TileW=SourceW*PixelScale,TileH=SourceH*PixelScale;
            for(float TY=PY[1];TY<PY[2];TY+=TileH)for(float TX=PX[1];TX<PX[2];TX+=TileW) {
                const float DW=FMath::Min(TileW,PX[2]-TX),DH=FMath::Min(TileH,PY[2]-TY);
                PictureRegion(Name,TX,TY,DW,DH,(UX[1]+.1f)/Texture->GetSizeX(),(VY[1]+.1f)/Texture->GetSizeY(),
                    (SourceW-.2f)*(DW/TileW)/Texture->GetSizeX(),(SourceH-.2f)*(DH/TileH)/Texture->GetSizeY(),PatchTint);
            }
            continue;
        }
        PictureRegion(Name,PX[I],PY[J],PX[I+1]-PX[I],PY[J+1]-PY[J],(UX[I]+.1f)/Texture->GetSizeX(),(VY[J]+.1f)/Texture->GetSizeY(),(UX[I+1]-UX[I]-.2f)/Texture->GetSizeX(),(VY[J+1]-VY[J]-.2f)/Texture->GetSizeY(),PatchTint);
    }
}
void AMaledictionHUD::L(float X,float Y,float X2,float Y2,FLinearColor Color,float Width)
{
    const FVector2D Delta(X2-X,Y2-Y);const float Length=static_cast<float>(Delta.Size());if(Length<.1f)return;
    Art(TEXT("ui_chrome_atlas"),4,(X+X2-Length)*.5f,(Y+Y2-Width)*.5f,Length,FMath::Max(1.f,Width),Color,FMath::RadiansToDegrees(FMath::Atan2(Y2-Y,X2-X)));
}
UFont* AMaledictionHUD::FontFor(float Size) const {return Size>=24&&HeadingFont?HeadingFont.Get():BodyFont?BodyFont.Get():GEngine->GetMediumFont();}
void AMaledictionHUD::T(const FString& Text,float X,float Y,float Size,FLinearColor Color)
{
    UFont* Font=FontFor(Size);float Scale=Size*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight());
    if(CombatForecastDrawWitness.CaptureText){
        float W=0,H=0;GetTextSize(Text,W,H,Font,Scale);FDemoTextDraw Line{Text,X,Y,W+1,H+2};
        auto& Lines=CombatForecastDrawWitness.CaptureText==1?CombatForecastDrawWitness.ForecastLines:CombatForecastDrawWitness.CaptureText==2?CombatForecastDrawWitness.CaptionLines:CombatForecastDrawWitness.CaptureText==4?CombatForecastDrawWitness.TargetLines:CombatForecastDrawWitness.DescriptionLines;Lines.Add(Line);
    }
    DrawText(Text,FLinearColor(0,0,0,.85f),OX+(X+1)*S,OY+(Y+2)*S,Font,Scale*S);
    DrawText(Text,Color,OX+X*S,OY+Y*S,Font,Scale*S);
}
void AMaledictionHUD::Gothic(const FString& Text,float X,float Y,float Size,FLinearColor Color)
{
    UFont* Font=TitleFont?TitleFont.Get():FontFor(Size);const float Scale=Size*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight());
    DrawText(Text,FLinearColor(0,0,0,.95f),OX+(X+2)*S,OY+(Y+3)*S,Font,Scale*S);
    DrawText(Text,Color,OX+X*S,OY+Y*S,Font,Scale*S);
}
void AMaledictionHUD::Center(const FString& Text,float X,float Y,float Size,FLinearColor Color)
{
    float W=0,H=0;UFont* Font=FontFor(Size);GetTextSize(Text,W,H,Font,Size*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight()));T(Text,X-W*.5f,Y,Size,Color);
}
void AMaledictionHUD::Wrap(const FString& Text,float X,float Y,float Width,float Size,FLinearColor Color)
{
    TArray<FString> Paragraphs;Text.ParseIntoArray(Paragraphs,TEXT("\n"),false);
    for(const FString& Paragraph:Paragraphs) {
    TArray<FString> Words;Paragraph.ParseIntoArray(Words,TEXT(" "),true);FString Line;float W=0,H=0;
    for(const FString& Word:Words) {
        FString Trial=Line.IsEmpty()?Word:Line+TEXT(" ")+Word;
        UFont* Font=FontFor(Size);GetTextSize(Trial,W,H,Font,Size*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight()));
        if(W>Width&&!Line.IsEmpty()) {T(Line,X,Y,Size,Color);Y+=Size+7;Line=Word;}else Line=Trial;
    }
    if(!Line.IsEmpty())T(Line,X,Y,Size,Color);
    Y+=Size+7;
    }
}
void AMaledictionHUD::Panel(float X,float Y,float W,float H,bool Ornate)
{
    Nine(TEXT("ui_chrome_atlas"),0,X,Y,W,H,Ornate?12.f:6.f,FLinearColor(.38f,.38f,.38f,.98f));
    if(Ornate)Frame(X,Y,W,H);
}
void AMaledictionHUD::Sigil(float X,float Y,float Radius,FLinearColor Color)
{
    Art(TEXT("ui_chrome_atlas"),11,X-Radius*1.7f,Y-Radius*1.7f,Radius*3.4f,Radius*3.4f,Color,0,true);
}
void AMaledictionHUD::Rule(float X,float Y,float W,FLinearColor Color)
{
    Art(TEXT("ui_chrome_atlas"),4,X,Y-4,W,8,Color);
}
void AMaledictionHUD::Frame(float X,float Y,float W,float H)
{
    Nine(TEXT("ui_chrome_atlas"),10,X,Y,W,H,FMath::Min(12.f,FMath::Min(W,H)*.18f),FLinearColor(.62f,.57f,.48f,1),true);
}
void AMaledictionHUD::Button(const FString& Id,const FString& Text,float X,float Y,float W,float H,bool Enabled)
{
    float MX=0,MY=0;GetOwningPlayerController()->GetMousePosition(MX,MY);MX=(MX-OX)/S;MY=(MY-OY)/S;
    const bool Hover=MouseNavigation&&MX>=X&&MX<=X+W&&MY>=Y&&MY<=Y+H;
    const bool Focused=!MouseNavigation&&Buttons.Num()==Focus;
    const bool AppearanceChoice=Screen==EDemoScreen::Creation&&(Id.StartsWith(TEXT("class"))||Id.StartsWith(TEXT("head_"))||Id.StartsWith(TEXT("tone_"))||Id.StartsWith(TEXT("accent_")));
    const bool Chosen=AppearanceChoice&&(Id==FString::Printf(TEXT("class%d"),SelectedClass)
        ||Id==FString::Printf(TEXT("head_%d"),Head)
        ||Id==FString::Printf(TEXT("tone_%d"),Complexion)
        ||Id==FString::Printf(TEXT("accent_%d"),Accent));
    const bool Ruby=AppearanceChoice?Chosen:(Hover||Focused);
    Nine(TEXT("ui_chrome_atlas"),Enabled?(Ruby?2:1):3,X,Y,W,H,FMath::Min(H*.28f,13.f),Enabled?FLinearColor(.72f,.72f,.72f,1):FLinearColor(.32f,.32f,.32f,1));
    // Ruby records the applied choice. A gold textured frame identifies the
    // next navigation target without making another class look selected.
    if(Enabled&&AppearanceChoice&&(Hover||Focused)&&!Chosen)
        Nine(TEXT("ui_chrome_atlas"),10,X-2,Y-2,W+4,H+4,FMath::Min(H*.28f,13.f),FLinearColor(1.f,.86f,.58f,1),true);
    float TextSize=H<32?16.f:H<39?18.f:23.f;
    float TextWidth=0,TextHeight=0;UFont* Font=FontFor(TextSize);GetTextSize(Text,TextWidth,TextHeight,Font,TextSize*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight()));
    if(TextWidth>W-24)TextSize=FMath::Max(12.f,TextSize*(W-24)/TextWidth);
    Center(Text,X+W*.5f,Y+(H-TextSize)*.5f-2,TextSize,Enabled?Ivory:Muted);
    Buttons.Add({Id,FVector2D(X,Y),FVector2D(W,H),Enabled});
}
void AMaledictionHUD::Bar(const FString& Label,float Value,float Max,float X,float Y,float Width,FLinearColor Color)
{
    float P=Max>0?FMath::Clamp(Value/Max,0.f,1.f):0;
    T(Label,X,Y,16,Ivory);T(FString::Printf(TEXT("%d / %d"),FMath::Max(0,FMath::RoundToInt(Value)),FMath::RoundToInt(Max)),X+Width-85,Y,16,Ivory);
    Nine(TEXT("ui_chrome_atlas"),5,X,Y+22,Width,14,4,FLinearColor(.66f,.66f,.66f,1));
    const int Fill=Label==TEXT("Blood")?7:Label==TEXT("Rage")?8:Label==TEXT("Magic")?9:6;
    const auto* Rect=FindVisualTextureRect("ui_chrome_atlas",Fill);UTexture2D* Texture=Textures.FindRef(FName(TEXT("ui_chrome_atlas")));
    if(Rect&&Texture&&P>0)PictureRegion(TEXT("ui_chrome_atlas"),X+4,Y+25,(Width-8)*P,8,Rect->Left/static_cast<float>(Texture->GetSizeX()),Rect->Top/static_cast<float>(Texture->GetSizeY()),Rect->Width()*P/Texture->GetSizeX(),Rect->Height()/static_cast<float>(Texture->GetSizeY()),FLinearColor(.8f,.8f,.8f,1));
}
void AMaledictionHUD::Atlas(const FString& Name,int Cell,float X,float Y,float W,float H,FLinearColor Tint,bool Flip,float Rotation)
{
    UTexture2D* Texture=Textures.FindRef(FName(*Name));if(!Texture)return;
    if(!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
    if(const AtlasFrameLayout* Frame=FindAtlasFrame(TCHAR_TO_UTF8(*Name),Cell)) {
        const bool Prop=Name==TEXT("prison_props_atlas");
        const float PropScale=FMath::Min(W/Frame->Ink.Width(),H/Frame->Ink.Height());
        const float ScaleX=Prop?PropScale:W/Frame->ReferenceHeight,ScaleY=Prop?PropScale:H/Frame->ReferenceHeight;
        const float FootX=X+W*.5f,FootY=Y+H;
        for(unsigned I=0;I<Frame->PatchCount;++I) {
            const AtlasPixelRect& Patch=GetAtlasPatch(*Frame,I);
            const auto UV=NormalizedAtlasUV(Patch,Texture->GetSizeX(),Texture->GetSizeY(),.02f);
            const float PW=Patch.Width()*ScaleX,PH=Patch.Height()*ScaleY;
            const float PX=Flip?FootX+(Frame->AnchorX-Patch.Right)*ScaleX:FootX+(Patch.Left-Frame->AnchorX)*ScaleX;
            const float PY=FootY+(Patch.Top-Frame->AnchorY)*ScaleY;
            const FVector2D Pivot(Flip?(Patch.Right-Frame->AnchorX)/Patch.Width():(Frame->AnchorX-Patch.Left)/Patch.Width(),(Frame->AnchorY-Patch.Top)/Patch.Height());
            DrawTexture(Texture,OX+PX*S,OY+PY*S,PW*S,PH*S,Flip?UV.U+UV.Width:UV.U,UV.V,Flip?-UV.Width:UV.Width,UV.Height,Tint,BLEND_Translucent,1,false,Rotation,Pivot);
        }
        return;
    }
    float UVX=(Cell%4)*.25f,UVY=(Cell/4)*.25f,UVW=.25f;
    if(Flip) {UVX+=.25f;UVW=-.25f;}
    DrawTexture(Texture,OX+X*S,OY+Y*S,W*S,H*S,UVX,UVY,UVW,.25f,Tint,BLEND_Translucent,1,false,Rotation,FVector2D(.5,.85));
}
FLinearColor AMaledictionHUD::AppearanceColor() const
{
    // Skin/fur and cloth are separate material masks. Never tint the whole
    // painted figure: that would recolour faces, eyes and hands with clothing.
    return FLinearColor::White;
}
FLinearColor AMaledictionHUD::ClassColor() const
{return ClassInk(SelectedClass);}
FString AMaledictionHUD::PlayerAtlasName(int Class) const
{
    const FString Name=Class==0?TEXT("vampire"):Class==1?TEXT("werewolf"):TEXT("necromancer");
    const bool Unarmed=Screen==EDemoScreen::Creation||(Screen==EDemoScreen::Combat?Combat.Unarmed:HasCharacter&&SmokeAtlasReview<0&&!Flags.Contains(TEXT("weapon")));
    if(const auto* Complete=FindCompletePlayerBody(static_cast<ClassId>(Class),Head,Unarmed))return U(Complete->TextureName);
    return Name+(Unarmed?TEXT("_unarmed_atlas"):TEXT("_atlas"));
}
void AMaledictionHUD::Sprite(int Class,int Cell,float X,float Y,float Height,FLinearColor Tint,bool Flip,float Rotation)
{
    Height*=ClassHeightScale(Class);
    const FString Name=PlayerAtlasName(Class);
    const CombatAnimationContext Context{static_cast<ClassId>(Class),EnemyKind::Guard,true,false};
    CombatMotion Motion=SampleCombatIdle(Context,Smoke&&Screen==EDemoScreen::Creation?.5f:Time,0,ReducedMotion);Motion.Cell=Cell;
    RigAtlas(Name,Cell,X,Y,Height,1,Motion.Rig,Tint,Flip);
}
void AMaledictionHUD::EnemySprite(EnemyKind Kind,int Pose,float X,float Y,float Height,FLinearColor Tint,float Rotation)
{
    int Col=Kind==EnemyKind::Guard?0:Kind==EnemyKind::Prisoner?1:Kind==EnemyKind::Boss?3:2;
    if(Kind==EnemyKind::Acolyte||Kind==EnemyKind::Infected) {Atlas(TEXT("additional_enemies_atlas"),Pose*4+(Kind==EnemyKind::Acolyte?0:1),X-Height*.5f,Y-Height,Height,Height,Tint,false,Rotation);return;}
    if(Kind==EnemyKind::Acolyte)Tint=Tint*FLinearColor(.62f,.9f,.76f,1);
    if(Kind==EnemyKind::Infected)Tint=Tint*FLinearColor(.76f,.82f,.63f,1);
    Atlas(TEXT("enemies_atlas"),Pose*4+Col,X-Height*.5f,Y-Height,Height,Height,Tint,false,Rotation);
}
UMaterialInstanceDynamic* AMaledictionHUD::AppearanceMID(const FString& Sheet,int Cell,bool HeadSheet,int Variant,int View,bool Foreground)
{
    if(!AppearanceMaterial)return nullptr;
    UTexture2D* Texture=Textures.FindRef(FName(*Sheet));if(!Texture)return nullptr;
    const int ClassIndex=Sheet.StartsWith(TEXT("vampire"))?0:Sheet.StartsWith(TEXT("werewolf"))?1:2;
    const ClassId Class=static_cast<ClassId>(ClassIndex);
    const bool OtherDraft=Screen==EDemoScreen::Creation&&ClassIndex!=SelectedClass;
    const int Tone=OtherDraft?CreationTones[ClassIndex]:Complexion,ClothIndex=OtherDraft?CreationCloths[ClassIndex]:Accent;
    const bool Untinted=Smoke&&SmokeAuthoredBankReview>=0&&SmokeAuthoredUntintedReview;
    const FString Key=HeadSheet?FString::Printf(TEXT("head_%s_%d_%d_%d_%d"),*Sheet,Variant,View,Tone,Untinted?1:0)
        :Foreground?FString::Printf(TEXT("foreground_%s_%d_%d_%d_%d"),*Sheet,Cell,Tone,ClothIndex,Untinted?1:0)
        :FString::Printf(TEXT("body_%s_%d_%d_%d_%d"),*Sheet,Cell,Tone,ClothIndex,Untinted?1:0);
    if(UMaterialInstanceDynamic* Existing=AppearanceMaterials.FindRef(FName(*Key)))return Existing;
    UMaterialInstanceDynamic* Material=UMaterialInstanceDynamic::Create(AppearanceMaterial,this);if(!Material)return nullptr;
    Material->SetTextureParameterValue(TEXT("SourceTexture"),Texture);
    Material->SetScalarParameterValue(TEXT("CanvasOutputSRGB"),1.f);
    Material->SetScalarParameterValue(TEXT("ClassKind"),ClassIndex);Material->SetScalarParameterValue(TEXT("Mode"),HeadSheet?1.f:0.f);
    const auto Cloth=Untinted?Malediction::AppearanceColor{1,1,1}:AppearanceClothColor(Class,ClothIndex);
    const auto Skin=Untinted?Malediction::AppearanceColor{1,1,1}:AppearanceToneColor(Class,Tone);
    Material->SetVectorParameterValue(TEXT("ClothTint"),FLinearColor(Cloth.R,Cloth.G,Cloth.B,1));
    Material->SetVectorParameterValue(TEXT("SkinTint"),FLinearColor(Skin.R,Skin.G,Skin.B,1));
    const auto Fur=AppearanceFurTone(Tone);
    Material->SetScalarParameterValue(TEXT("FurCanonicalEnabled"),Class==ClassId::Werewolf&&!Untinted?1.f:0.f);
    Material->SetVectorParameterValue(TEXT("FurChroma"),FLinearColor(Fur.Chroma.R,Fur.Chroma.G,Fur.Chroma.B,1));
    Material->SetScalarParameterValue(TEXT("FurBrightness"),Fur.Brightness);
    Material->SetScalarParameterValue(TEXT("FurSourceFamilyGain"),HeadSheet?AppearanceFurSourceFamilyGain(Variant):1.f);
    if(HeadSheet&&Class==ClassId::Werewolf) {
        const auto Mouth=AppearanceFurMouthRect(Variant,View);
        Material->SetVectorParameterValue(TEXT("FurMouthRect"),FLinearColor(Mouth.Left,Mouth.Top,Mouth.Right,Mouth.Bottom));
        for(int I=0;I<2;++I){const auto EyeRegion=AppearanceFurEyeRect(Variant,View,I);Material->SetVectorParameterValue(*FString::Printf(TEXT("FurEyeRect%d"),I),FLinearColor(EyeRegion.Left,EyeRegion.Top,EyeRegion.Right,EyeRegion.Bottom));}
    }
    const float TW=static_cast<float>(Texture->GetSizeX()),TH=static_cast<float>(Texture->GetSizeY());
    auto Rect=[&](const TCHAR* Name,const AtlasPixelRect& R) {Material->SetVectorParameterValue(Name,FLinearColor(R.Left/TW,R.Top/TH,R.Right/TW,R.Bottom/TH));};
    if(HeadSheet) {
        if(const auto* H=FindAppearanceHeadFrame(TCHAR_TO_UTF8(*Sheet),Variant,View)) {
            // Back views contain hair/hood only; the face mask is deliberately empty.
            const float RH=H->ReferenceHeight;
            Material->SetVectorParameterValue(TEXT("NeckPoint"),FLinearColor(H->NeckX/TW,H->NeckY/TH,0,0));
            Material->SetVectorParameterValue(TEXT("FaceRect"),View==2?FLinearColor(0,0,0,0):FLinearColor((H->NeckX-RH*.34f)/TW,(H->NeckY-RH*.80f)/TH,(H->NeckX+RH*.34f)/TW,(H->NeckY+RH*.02f)/TH));
        }
    } else if(const auto* B=FindAppearanceBodyFrame(TCHAR_TO_UTF8(*Sheet),Cell)) {
        for(int I=0;I<4;++I)Rect(*FString::Printf(TEXT("SkinRect%d"),I),B->Skin[I]);
        for(int I=0;I<3;++I)Rect(*FString::Printf(TEXT("HeadRect%d"),I),Foreground?AtlasPixelRect{0,0,0,0}:B->HeadRects[I]);
        Material->SetVectorParameterValue(TEXT("NeckPoint"),FLinearColor(B->NeckX/TW,B->NeckY/TH,0,0));
        Material->SetVectorParameterValue(TEXT("ClothSample"),FLinearColor(B->ClothX/TW,B->ClothY/TH,1.f/TW,1.f/TH));
    }
    AppearanceMaterials.Add(FName(*Key),Material);return Material;
}
// Complete authored frames use rigid quads; their source pixels supply the pose.
UMaterialInstanceDynamic* AMaledictionHUD::AuthoredAppearanceMID(const AuthoredSelection& Selection,bool Foreground)
{
    if(!Selection||!AppearanceMaterial)return nullptr;
    const auto& Bank=*Selection.Bank;const auto& Body=Selection.Frame->Appearance;
    UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.TextureName)));
    if(!Texture)return nullptr;
    UTexture2D* FurMask=nullptr;
    if(Bank.FurMaskTexture) {
        FurMask=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.FurMaskTexture)));
        if(!FurMask||AuthoredTexturePlaceholder(FurMask)||FurMask->GetSizeX()!=Bank.TextureWidth||FurMask->GetSizeY()!=Bank.TextureHeight
            ||!FurMask->GetResource()||!FurMask->GetResource()->TextureRHI.IsValid())return nullptr;
    }
    UTexture2D* ClothMask=nullptr;
    if(Bank.ClothMaskTexture) {
        ClothMask=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.ClothMaskTexture)));
        if(!ClothMask||AuthoredTexturePlaceholder(ClothMask)||ClothMask->GetSizeX()!=Bank.TextureWidth||ClothMask->GetSizeY()!=Bank.TextureHeight
            ||!ClothMask->GetResource()||!ClothMask->GetResource()->TextureRHI.IsValid())return nullptr;
    }
    const int ClassIndex=static_cast<int>(Bank.Context.Class);
    const bool RetainHead=AuthoredRetainsSourceHead(Bank,Head)&&!Foreground;
    const bool Untinted=Smoke&&SmokeAuthoredBankReview>=0&&SmokeAuthoredUntintedReview;
    const FString Key=FString::Printf(TEXT("authored_%s_%u_%d_%d_%d_%d_%d_%d"),UTF8_TO_TCHAR(Bank.TextureName),Selection.Index,Complexion,Accent,Head,RetainHead?1:0,Foreground?1:0,Untinted?1:0);
    if(UMaterialInstanceDynamic* Existing=AppearanceMaterials.FindRef(FName(*Key)))return Existing;
    UMaterialInstanceDynamic* Material=UMaterialInstanceDynamic::Create(AppearanceMaterial,this);if(!Material)return nullptr;
    Material->SetTextureParameterValue(TEXT("SourceTexture"),Texture);
    if(FurMask)Material->SetTextureParameterValue(TEXT("FurMaskTexture"),FurMask);
    Material->SetScalarParameterValue(TEXT("FurMaskEnabled"),FurMask?1.f:0.f);
    if(ClothMask)Material->SetTextureParameterValue(TEXT("ClothMaskTexture"),ClothMask);
    Material->SetScalarParameterValue(TEXT("ClothMaskEnabled"),ClothMask?1.f:0.f);
    Material->SetScalarParameterValue(TEXT("CanvasOutputSRGB"),1.f);
    Material->SetScalarParameterValue(TEXT("ClassKind"),ClassIndex);Material->SetScalarParameterValue(TEXT("Mode"),0.f);
    const auto Cloth=Untinted?Malediction::AppearanceColor{1,1,1}:AppearanceClothColor(Bank.Context.Class,Accent);
    const auto Skin=Untinted?Malediction::AppearanceColor{1,1,1}:AppearanceToneColor(Bank.Context.Class,Complexion);
    Material->SetVectorParameterValue(TEXT("ClothTint"),FLinearColor(Cloth.R,Cloth.G,Cloth.B,1));
    Material->SetVectorParameterValue(TEXT("SkinTint"),FLinearColor(Skin.R,Skin.G,Skin.B,1));
    const auto Fur=AppearanceFurTone(Complexion);
    Material->SetScalarParameterValue(TEXT("FurCanonicalEnabled"),Bank.Context.Class==ClassId::Werewolf&&!Untinted?1.f:0.f);
    Material->SetVectorParameterValue(TEXT("FurChroma"),FLinearColor(Fur.Chroma.R,Fur.Chroma.G,Fur.Chroma.B,1));
    Material->SetScalarParameterValue(TEXT("FurBrightness"),Fur.Brightness);
    Material->SetScalarParameterValue(TEXT("FurSourceFamilyGain"),Bank.FurSourceFamilyGain);
    Material->SetScalarParameterValue(TEXT("FurBodyMeasured"),Selection.Frame->FurBodyRectCount>0?1.f:0.f);
    const float TW=static_cast<float>(Texture->GetSizeX()),TH=static_cast<float>(Texture->GetSizeY());
    auto Rect=[&](const TCHAR* Name,const AtlasPixelRect& R){Material->SetVectorParameterValue(Name,FLinearColor(R.Left/TW,R.Top/TH,R.Right/TW,R.Bottom/TH));};
    for(int I=0;I<4;++I)Rect(*FString::Printf(TEXT("SkinRect%d"),I),Body.Skin[I]);
    for(unsigned I=0;I<64;++I)Rect(*FString::Printf(TEXT("FurBodyRect%u"),I),I<Selection.Frame->FurBodyRectCount?Selection.Frame->FurBodyRects[I]:AtlasPixelRect{0,0,0,0});
    for(int I=0;I<3;++I)Rect(*FString::Printf(TEXT("HeadRect%d"),I),RetainHead||Foreground||I>=Body.HeadRectCount?AtlasPixelRect{0,0,0,0}:Body.HeadRects[I]);
    Rect(TEXT("PreservedHeadRect"),RetainHead?Body.Head:AtlasPixelRect{0,0,0,0});
    Rect(TEXT("FurMouthRect"),RetainHead?Selection.Frame->FurMouthRect:AtlasPixelRect{0,0,0,0});
    Rect(TEXT("FurEyeRect0"),RetainHead?Selection.Frame->FurEyeRect:AtlasPixelRect{0,0,0,0});
    Rect(TEXT("FurEyeRect1"),AtlasPixelRect{0,0,0,0});
    for(int I=0;I<3;++I)Rect(*FString::Printf(TEXT("FurHeadRect%d"),I),RetainHead&&I<Body.HeadRectCount?Body.HeadRects[I]:AtlasPixelRect{0,0,0,0});
    const auto& MeasuredFace=Selection.Frame->FaceRect;
    const AtlasPixelRect Face=MeasuredFace.Width()>0?MeasuredFace:Body.Head;
    Rect(TEXT("FaceRect"),RetainHead&&Body.View!=AppearanceHeadView::Back?Face:AtlasPixelRect{0,0,0,0});
    Material->SetVectorParameterValue(TEXT("NeckPoint"),FLinearColor(Body.NeckX/TW,Body.NeckY/TH,0,0));
    Material->SetVectorParameterValue(TEXT("ClothSample"),FLinearColor(Body.ClothX/TW,Body.ClothY/TH,1.f/TW,1.f/TH));
    AppearanceMaterials.Add(FName(*Key),Material);return Material;
}
bool AMaledictionHUD::AppearanceSwatch(int Choice,bool Skin,float X,float Y,float W,float H)
{
    const CombatAnimationContext Context{static_cast<ClassId>(SelectedClass),EnemyKind::Guard,true,false};
    // Swatches share one measured neutral material sample per class. A head
    // change must not change the advertised colour or remove its preview.
    auto Pose=SampleAuthoredLocomotion(Context,AuthoredDirection::Front,false,0,0,true,false,0).Pose;
    if(!Pose)Pose=SampleAuthoredLocomotion(Context,AuthoredDirection::Front,false,0,0,false,false,0).Pose;
    if(!Pose||!Canvas)return false;
    UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Pose.Bank->TextureName)));
    if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return false;
    const auto& Body=Pose.Frame->Appearance;
    float SampleX=Body.ClothX,SampleY=Body.ClothY,RadiusX=4,RadiusY=4;
    if(SelectedClass==1&&!Skin){SampleX=205;SampleY=145;}
    if(Skin) {
        // Sample an actual painted skin/fur region; the same material that
        // dresses this complete character supplies the preview's colour.
        const AtlasPixelRect* Region=nullptr;
        if(SelectedClass==1&&Pose.Frame->FurBodyRectCount)Region=&Pose.Frame->FurBodyRects[0];
        else for(const auto& Candidate:Body.Skin)if(Candidate.Width()>2&&Candidate.Height()>2){Region=&Candidate;break;}
        if(SelectedClass==1){SampleX=145;SampleY=174;}
        else {
            if(!Region)return false;
            SampleX=(Region->Left+Region->Right)*.5f;SampleY=(Region->Top+Region->Bottom)*.5f;
            RadiusX=FMath::Min(4.f,Region->Width()*.3f);RadiusY=FMath::Min(4.f,Region->Height()*.3f);
        }
    }
    const int PreviousTone=Complexion,PreviousCloth=Accent,PreviousHead=Head;
    Head=0;
    if(Skin)Complexion=Choice;else Accent=Choice;
    UMaterialInstanceDynamic* Material=AuthoredAppearanceMID(Pose);
    Complexion=PreviousTone;Accent=PreviousCloth;Head=PreviousHead;
    if(!Material)return false;
    const float TW=static_cast<float>(Texture->GetSizeX()),TH=static_cast<float>(Texture->GetSizeY());
    FCanvasUVTri A,B;
    A.V0_Pos=FVector2D(OX+X*S,OY+Y*S);A.V1_Pos=FVector2D(OX+(X+W)*S,OY+Y*S);A.V2_Pos=FVector2D(OX+(X+W)*S,OY+(Y+H)*S);
    A.V0_UV=FVector2D((SampleX-RadiusX)/TW,(SampleY-RadiusY)/TH);
    A.V1_UV=FVector2D((SampleX+RadiusX)/TW,(SampleY-RadiusY)/TH);
    A.V2_UV=FVector2D((SampleX+RadiusX)/TW,(SampleY+RadiusY)/TH);
    A.V0_Color=A.V1_Color=A.V2_Color=FLinearColor::White;
    B=A;B.V1_Pos=A.V2_Pos;B.V1_UV=A.V2_UV;B.V2_Pos=FVector2D(OX+X*S,OY+(Y+H)*S);B.V2_UV=FVector2D((SampleX-RadiusX)/TW,(SampleY+RadiusY)/TH);
    FCanvasTriangleItem Item(TArray<FCanvasUVTri>{A,B},Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;
    Item.MaterialRenderProxy=Material->GetRenderProxy();Canvas->DrawItem(Item);
    ++TexturedVisualCount;++AppearanceMaterialDrawCount;
    Nine(TEXT("ui_chrome_atlas"),10,X-1,Y-1,W+2,H+2,3,Gold,true);
    return true;
}
bool AMaledictionHUD::GuardChair(float X,float Y,float Height,FLinearColor Tint,bool Flip)
{
    const CombatAnimationContext Context{ClassId::Vampire,EnemyKind::Guard,false,false};
    const auto* Bank=FindAuthoredWorldBank(Context,AuthoredDirection::East,AuthoredWorldAction::DealCards);
    UTexture2D* Texture=Textures.FindRef(TEXT("guard_chair"));
    if(!Bank||!Bank->Count||!Bank->Frames[0].HasSeatContact||!Texture||AuthoredTexturePlaceholder(Texture)||!Texture->GetResource()
        ||!Texture->GetResource()->TextureRHI.IsValid()||Texture->GetSizeX()!=1324||Texture->GetSizeY()!=1188
        ||Texture->GetResource()->TextureRHI->GetSizeX()!=1324||Texture->GetResource()->TextureRHI->GetSizeY()!=1188)return false;
    const auto& Frame=Bank->Frames[0];
    // One stationary chair aligns to the neutral seated pose. Animated
    // characters, not furniture, move through subsequent social/rise keys.
    const auto Seat=AuthoredBodyPoint(Frame,Frame.SeatContact.X,Frame.SeatContact.Y,X,Y,Height,1,Flip);
    const float Scale=(Y-Seat.Y)/(1012.f-709.f);if(Scale<=0)return false;
    const float Sign=Flip?-1.f:1.f,FloorX=Seat.X-(686.f-672.f)*Scale*Sign;
    const float Left=FloorX+(320.f-672.f)*Scale*Sign,Right=FloorX+(1030.f-672.f)*Scale*Sign;
    PictureRegion(TEXT("guard_chair"),FMath::Min(Left,Right),Y+(82.f-1012.f)*Scale,710.f*Scale,1038.f*Scale,
        (Flip?1030.f:320.f)/1324.f,82.f/1188.f,(Flip?-710.f:710.f)/1324.f,1038.f/1188.f,Tint);
    return true;
}
bool AMaledictionHUD::AuthoredSprite(const AuthoredSelection& Selection,float X,float Y,float Height,FLinearColor Tint,bool Flip)
{
    LastAuthoredDrawFrame=MAX_uint64;LastAuthoredDrawTriangles=0;
    if(!Selection||!Canvas||Height<=0)return false;
    const auto& Bank=*Selection.Bank;const auto& Frame=*Selection.Frame;
    if(Bank.Context.Player&&!AuthoredBankMatchesHead(Bank,Head))return false;
    UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.TextureName)));
    if(!Texture||AuthoredTexturePlaceholder(Texture)||Texture->GetSizeX()!=Bank.TextureWidth||Texture->GetSizeY()!=Bank.TextureHeight||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid()
        ||Texture->GetResource()->TextureRHI->GetSizeX()!=Bank.TextureWidth||Texture->GetResource()->TextureRHI->GetSizeY()!=Bank.TextureHeight)return false;
    UMaterialInstanceDynamic* BodyMaterial=nullptr;UMaterialInstanceDynamic* HeadMaterial=nullptr;UMaterialInstanceDynamic* ForegroundMaterial=nullptr;
    UTexture2D* HeadTexture=nullptr;const AppearanceHeadFrame* HeadFrame=nullptr;
    const int View=static_cast<int>(Frame.Appearance.View),Variant=FMath::Clamp(Head,0,AppearanceHeadCount-1);
    if(Bank.Context.Player) {
        BodyMaterial=AuthoredAppearanceMID(Selection);if(!BodyMaterial)return false;
        if(!AuthoredRetainsSourceHead(Bank,Variant)) {
            const FString HeadSheet=U(AppearanceHeadAtlas(Bank.Context.Class));
            HeadTexture=Textures.FindRef(FName(*HeadSheet));HeadFrame=FindAppearanceHeadFrame(TCHAR_TO_UTF8(*HeadSheet),Variant,View);
            if(!HeadTexture||AuthoredTexturePlaceholder(HeadTexture)||!HeadTexture->GetResource()||!HeadTexture->GetResource()->TextureRHI.IsValid()||!HeadFrame
                ||HeadTexture->GetResource()->TextureRHI->GetSizeX()!=HeadTexture->GetSizeX()
                ||HeadTexture->GetResource()->TextureRHI->GetSizeY()!=HeadTexture->GetSizeY())return false;
            HeadMaterial=AppearanceMID(HeadSheet,Variant*4+View,true,Variant,View);if(!HeadMaterial)return false;
            if(Frame.Appearance.ForegroundRectCount>0){ForegroundMaterial=AuthoredAppearanceMID(Selection,true);if(!ForegroundMaterial)return false;}
        }
    }
    auto CanvasPoint=[&](CombatVertex P){return FVector2D(OX+P.X*S,OY+P.Y*S);};
    auto BodyPoint=[&](float PX,float PY){return CanvasPoint(AuthoredBodyPoint(Frame,PX,PY,X,Y,Height,1.f,Flip));};
    auto Quad=[&](UTexture2D* Source,const AtlasPixelRect& R,UMaterialInstanceDynamic* Material,auto Point) {
        auto UV=[&](float PX,float PY){return FVector2D(FMath::Clamp(PX,R.Left+.02f,R.Right-.02f)/Source->GetSizeX(),FMath::Clamp(PY,R.Top+.02f,R.Bottom-.02f)/Source->GetSizeY());};
        FCanvasUVTri A,B;A.V0_Pos=Point(R.Left,R.Top);A.V1_Pos=Point(R.Right,R.Top);A.V2_Pos=Point(R.Right,R.Bottom);
        A.V0_UV=UV(R.Left,R.Top);A.V1_UV=UV(R.Right,R.Top);A.V2_UV=UV(R.Right,R.Bottom);A.V0_Color=A.V1_Color=A.V2_Color=Tint;
        B=A;B.V1_Pos=A.V2_Pos;B.V1_UV=A.V2_UV;B.V2_Pos=Point(R.Left,R.Bottom);B.V2_UV=UV(R.Left,R.Bottom);
        FCanvasTriangleItem Item(TArray<FCanvasUVTri>{A,B},Source->GetResource());Item.BlendMode=SE_BLEND_Translucent;
        if(Material){Item.MaterialRenderProxy=Material->GetRenderProxy();++AppearanceMaterialDrawCount;}
        Canvas->DrawItem(Item);++TexturedVisualCount;LastRigTriangleCount+=2;CombatRenderWitness.TriangleCount+=2;
    };
    LastRigTriangleCount=0;LastRigCell=static_cast<int>(Selection.Index);
    for(unsigned I=0;I<AuthoredSourcePatchCount(Frame);++I)Quad(Texture,GetAuthoredSourcePatch(Frame,I),BodyMaterial,BodyPoint);
    CombatRenderWitness.AuthoredBodyTriangles=2*AuthoredSourcePatchCount(Frame);CombatRenderWitness.AuthoredHeadTriangles=0;
    if(HeadFrame) {
        const auto& R=HeadFrame->Ink;const AtlasPixelRect HeadRect{R.Left,R.Top,R.Right,R.Bottom};
        auto HeadPoint=[&](float PX,float PY){return CanvasPoint(AuthoredHeadPoint(Frame,*HeadFrame,PX,PY,X,Y,Height,1.f,Flip));};
        Quad(HeadTexture,HeadRect,HeadMaterial,HeadPoint);++AppearanceHeadDrawCount;
        LastAppearanceVariant=Variant;LastAppearanceView=View;LastAppearanceHeadTriangles=2;CombatRenderWitness.AuthoredHeadTriangles=2;
        for(int I=0;I<Frame.Appearance.ForegroundRectCount;++I)Quad(Texture,Frame.Appearance.ForegroundRects[I],ForegroundMaterial,BodyPoint);
    }
    CombatRenderWitness.Authored=true;CombatRenderWitness.AuthoredZeroDeformation=true;CombatRenderWitness.AuthoredZeroBlend=true;
    CombatRenderWitness.AuthoredMirrored=Flip;
    CombatRenderWitness.AuthoredRetainedHead=AuthoredRetainsSourceHead(Bank,Variant);CombatRenderWitness.AuthoredBankHeadVariant=Bank.HeadVariant;CombatRenderWitness.AuthoredTexture=UTF8_TO_TCHAR(Bank.TextureName);
    CombatRenderWitness.AuthoredBankName=UTF8_TO_TCHAR(AuthoredBankKey(Bank));
    CombatRenderWitness.AuthoredFrameIndex=static_cast<int>(Selection.Index);CombatRenderWitness.AuthoredSelectedStart=Selection.StartFraction;CombatRenderWitness.AuthoredSelectedEnd=Selection.EndFraction;
    const auto Neck=AuthoredBodyPoint(Frame,Frame.Appearance.NeckX,Frame.Appearance.NeckY,X,Y,Height,1.f,Flip);
    CombatRenderWitness.AuthoredNeckX=Neck.X;CombatRenderWitness.AuthoredNeckY=Neck.Y;
    CombatRenderWitness.AuthoredFootX=X;CombatRenderWitness.AuthoredFootY=Y;CombatRenderWitness.AuthoredHeight=Height;
    CombatRenderWitness.AuthoredTint=Tint;CombatRenderWitness.AuthoredMaterial=BodyMaterial!=nullptr;CombatRenderWitness.AuthoredHeadVariant=Bank.Context.Player?Variant:0;
    CombatRenderWitness.AuthoredUntintedCalibration=Smoke&&SmokeAuthoredBankReview>=0&&SmokeAuthoredUntintedReview;
    CombatRenderWitness.AuthoredTone=Bank.Context.Player?Complexion:0;CombatRenderWitness.AuthoredCloth=Bank.Context.Player?Accent:0;
    CombatRenderWitness.AuthoredSkinTint=FLinearColor::White;CombatRenderWitness.AuthoredClothTint=FLinearColor::White;CombatRenderWitness.AuthoredCanvasOutputSRGB=0;
    CombatRenderWitness.AuthoredHeadMaterial=HeadMaterial!=nullptr;
    CombatRenderWitness.AuthoredHeadSkinTint=FLinearColor::White;CombatRenderWitness.AuthoredHeadClothTint=FLinearColor::White;
    CombatRenderWitness.AuthoredFurCanonical=false;CombatRenderWitness.AuthoredHeadFurCanonical=false;
    CombatRenderWitness.AuthoredFurChroma=FLinearColor::White;CombatRenderWitness.AuthoredFurBrightness=1;
    CombatRenderWitness.AuthoredFurSourceFamilyGain=1;CombatRenderWitness.AuthoredHeadFurSourceFamilyGain=1;
    CombatRenderWitness.AuthoredFurMaskTexture.Empty();CombatRenderWitness.AuthoredFurMaskEnabled=false;
    CombatRenderWitness.AuthoredClothMaskTexture.Empty();CombatRenderWitness.AuthoredClothMaskEnabled=false;
    if(BodyMaterial) {
        CombatRenderWitness.AuthoredSkinTint=BodyMaterial->K2_GetVectorParameterValue(TEXT("SkinTint"));
        CombatRenderWitness.AuthoredClothTint=BodyMaterial->K2_GetVectorParameterValue(TEXT("ClothTint"));
        CombatRenderWitness.AuthoredCanvasOutputSRGB=BodyMaterial->K2_GetScalarParameterValue(TEXT("CanvasOutputSRGB"));
        CombatRenderWitness.AuthoredFurCanonical=BodyMaterial->K2_GetScalarParameterValue(TEXT("FurCanonicalEnabled"))>.5f;
        CombatRenderWitness.AuthoredFurChroma=BodyMaterial->K2_GetVectorParameterValue(TEXT("FurChroma"));
        CombatRenderWitness.AuthoredFurBrightness=BodyMaterial->K2_GetScalarParameterValue(TEXT("FurBrightness"));
        CombatRenderWitness.AuthoredFurSourceFamilyGain=BodyMaterial->K2_GetScalarParameterValue(TEXT("FurSourceFamilyGain"));
        CombatRenderWitness.AuthoredFurMaskEnabled=BodyMaterial->K2_GetScalarParameterValue(TEXT("FurMaskEnabled"))>.5f;
        CombatRenderWitness.AuthoredClothMaskEnabled=BodyMaterial->K2_GetScalarParameterValue(TEXT("ClothMaskEnabled"))>.5f;
        if(CombatRenderWitness.AuthoredClothMaskEnabled) {
            if(const UTexture* MaskTexture=BodyMaterial->K2_GetTextureParameterValue(TEXT("ClothMaskTexture")))CombatRenderWitness.AuthoredClothMaskTexture=MaskTexture->GetName();
        }
        if(CombatRenderWitness.AuthoredFurMaskEnabled){
            if(const UTexture* MaskTexture=BodyMaterial->K2_GetTextureParameterValue(TEXT("FurMaskTexture")))CombatRenderWitness.AuthoredFurMaskTexture=MaskTexture->GetName();
        }
        if(CombatRenderWitness.AuthoredRetainedHead)CombatRenderWitness.AuthoredHeadFurSourceFamilyGain=CombatRenderWitness.AuthoredFurSourceFamilyGain;
        CombatRenderWitness.AuthoredHeadFurCanonical=CombatRenderWitness.AuthoredFurCanonical;
    }
    if(HeadMaterial) {
        CombatRenderWitness.AuthoredHeadSkinTint=HeadMaterial->K2_GetVectorParameterValue(TEXT("SkinTint"));
        CombatRenderWitness.AuthoredHeadClothTint=HeadMaterial->K2_GetVectorParameterValue(TEXT("ClothTint"));
        CombatRenderWitness.AuthoredHeadFurCanonical=HeadMaterial->K2_GetScalarParameterValue(TEXT("FurCanonicalEnabled"))>.5f;
        CombatRenderWitness.AuthoredHeadFurSourceFamilyGain=HeadMaterial->K2_GetScalarParameterValue(TEXT("FurSourceFamilyGain"));
    }
    const auto HeadJoint=HeadFrame?AuthoredHeadPoint(Frame,*HeadFrame,HeadFrame->NeckX,HeadFrame->NeckY,X,Y,Height,1.f,Flip):Neck;
    CombatRenderWitness.AuthoredHeadJointX=HeadJoint.X;CombatRenderWitness.AuthoredHeadJointY=HeadJoint.Y;
    CombatRenderWitness.AuthoredWeaponContact=Frame.HasWeaponContact;
    if(Frame.HasWeaponContact) {
        const auto Weapon=AuthoredBodyPoint(Frame,Frame.WeaponContact.X,Frame.WeaponContact.Y,X,Y,Height,1.f,Flip);
        CombatRenderWitness.AuthoredWeaponX=Weapon.X;CombatRenderWitness.AuthoredWeaponY=Weapon.Y;
    }
    const auto Drink=ProjectAuthoredDrink(Selection,X,Y,Height,Flip);
    CombatRenderWitness.AuthoredDrink=Drink.Valid;CombatRenderWitness.AuthoredDrinkContact=Drink.Contact;CombatRenderWitness.AuthoredDrinkLipVisible=Drink.LipVisible;
    CombatRenderWitness.AuthoredDrinkBottleVisible=Drink.BottleVisible;
    CombatRenderWitness.AuthoredDrinkMouthX=Drink.Mouth.X;CombatRenderWitness.AuthoredDrinkMouthY=Drink.Mouth.Y;
    CombatRenderWitness.AuthoredDrinkGripX=Drink.Grip.X;CombatRenderWitness.AuthoredDrinkGripY=Drink.Grip.Y;
    CombatRenderWitness.AuthoredDrinkLipX=Drink.BottleLip.X;CombatRenderWitness.AuthoredDrinkLipY=Drink.BottleLip.Y;
    CombatRenderWitness.AuthoredDrinkBottleLeft=Drink.BottleMin.X;CombatRenderWitness.AuthoredDrinkBottleTop=Drink.BottleMin.Y;
    CombatRenderWitness.AuthoredDrinkBottleRight=Drink.BottleMax.X;CombatRenderWitness.AuthoredDrinkBottleBottom=Drink.BottleMax.Y;
    CombatRenderWitness.AuthoredDrinkHeadHeight=Drink.HeadHeight;
    LastAuthoredDrawWitness=CombatRenderWitness;LastAuthoredDrawFrame=GFrameCounter;LastAuthoredDrawTriangles=LastRigTriangleCount;
    return true;
}
void AMaledictionHUD::AuthoredActorWitness(const FString& Id,const FString& State,const AuthoredSelection& Selection,const CombatAnimationContext& Context,float X,float Y,float Height,bool Flip,float WorldX,float WorldY,float Speed)
{
    if(!Selection||LastAuthoredDrawFrame!=GFrameCounter)return;
    const auto& Draw=LastAuthoredDrawWitness;
    if(!Draw.Authored||Draw.AuthoredTexture!=UTF8_TO_TCHAR(Selection.Bank->TextureName)||Draw.AuthoredFrameIndex!=static_cast<int>(Selection.Index)
        ||FMath::Abs(Draw.AuthoredFootX-X)>.01f||FMath::Abs(Draw.AuthoredFootY-Y)>.01f||FMath::Abs(Draw.AuthoredHeight-Height)>.01f)return;
    FActorRenderWitness W;W.Id=Id;W.State=State;W.Sheet=Draw.AuthoredTexture;W.Kind=static_cast<int>(Context.Kind);W.Player=Context.Player;
    W.Cell=Draw.AuthoredFrameIndex;W.Triangles=LastAuthoredDrawTriangles;W.Textured=Draw.AuthoredBodyTriangles==2*AuthoredSourcePatchCount(*Selection.Frame);
    W.Speed=FMath::Max(0.f,Speed);W.Moving=State==TEXT("Walk")||W.Speed>.001f;W.WorldX=WorldX;W.WorldY=WorldY;W.ScreenX=X;W.ScreenY=Y;
    W.Authored=true;W.AuthoredZeroDeformation=Draw.AuthoredZeroDeformation;W.AuthoredZeroBlend=Draw.AuthoredZeroBlend;W.AuthoredRetainedHead=Draw.AuthoredRetainedHead;
    W.AuthoredBankName=Draw.AuthoredBankName;
    W.AuthoredMirrored=Flip;
    W.AuthoredTint=Draw.AuthoredTint;W.AuthoredMaterial=Draw.AuthoredMaterial;
    W.AuthoredHeadVariant=Draw.AuthoredHeadVariant;W.AuthoredBankHeadVariant=Draw.AuthoredBankHeadVariant;W.AuthoredTone=Draw.AuthoredTone;W.AuthoredCloth=Draw.AuthoredCloth;
    W.AuthoredSkinTint=Draw.AuthoredSkinTint;W.AuthoredClothTint=Draw.AuthoredClothTint;W.AuthoredCanvasOutputSRGB=Draw.AuthoredCanvasOutputSRGB;
    W.AuthoredHeadMaterial=Draw.AuthoredHeadMaterial;W.AuthoredHeadSkinTint=Draw.AuthoredHeadSkinTint;W.AuthoredHeadClothTint=Draw.AuthoredHeadClothTint;
    W.AuthoredFurCanonical=Draw.AuthoredFurCanonical;W.AuthoredHeadFurCanonical=Draw.AuthoredHeadFurCanonical;
    W.AuthoredFurChroma=Draw.AuthoredFurChroma;W.AuthoredFurBrightness=Draw.AuthoredFurBrightness;
    W.AuthoredFurSourceFamilyGain=Draw.AuthoredFurSourceFamilyGain;W.AuthoredHeadFurSourceFamilyGain=Draw.AuthoredHeadFurSourceFamilyGain;
    W.AuthoredFurMaskTexture=Draw.AuthoredFurMaskTexture;W.AuthoredFurMaskEnabled=Draw.AuthoredFurMaskEnabled;
    W.AuthoredClothMaskTexture=Draw.AuthoredClothMaskTexture;W.AuthoredClothMaskEnabled=Draw.AuthoredClothMaskEnabled;
    W.AuthoredBodyTriangles=Draw.AuthoredBodyTriangles;W.AuthoredHeadTriangles=Draw.AuthoredHeadTriangles;W.AuthoredHeight=Height;
    W.AuthoredPurpose=static_cast<int>(Selection.Bank->Purpose);W.AuthoredDirection=static_cast<int>(Selection.Bank->Direction);W.AuthoredWorldAction=static_cast<int>(Selection.Bank->WorldAction);
    W.AuthoredProgress=Selection.Progress;W.AuthoredSelectedStart=Selection.StartFraction;W.AuthoredSelectedEnd=Selection.EndFraction;
    W.AuthoredNeckX=Draw.AuthoredNeckX;W.AuthoredNeckY=Draw.AuthoredNeckY;W.AuthoredHeadJointX=Draw.AuthoredHeadJointX;W.AuthoredHeadJointY=Draw.AuthoredHeadJointY;
    const auto& Source=Selection.Frame->Sprite.Source;
    const auto A=AuthoredBodyPoint(*Selection.Frame,Source.Left,Source.Top,X,Y,Height,1.f,Flip);
    const auto B=AuthoredBodyPoint(*Selection.Frame,Source.Right,Source.Bottom,X,Y,Height,1.f,Flip);
    W.Visible=FMath::Max(A.X,B.X)>0&&FMath::Min(A.X,B.X)<1280&&B.Y>77&&A.Y<646;
    // Source-pixel landmarks must be measured before claiming painted-joint
    // motion. Leave them unavailable instead of substituting rig probes.
    W.MeasuredLandmarksAvailable=false;
    ActorRenderWitnesses.Add(W);
}

void AMaledictionHUD::HeadPortrait(int Class,int Variant,float X,float Y,float W,float H,FLinearColor Tint)
{
    const FString Sheet=U(AppearanceHeadAtlas(static_cast<ClassId>(Class)));
    UTexture2D* Texture=Textures.FindRef(FName(*Sheet));
    const auto* HeadFrame=FindAppearanceHeadFrame(TCHAR_TO_UTF8(*Sheet),Variant,0);
    if(!Texture||!Texture->GetResource()||!HeadFrame||W<=0||H<=0)return;
    const auto& Rect=HeadFrame->Ink;
    const float Ratio=FMath::Min(W/Rect.Width(),H/Rect.Height()),PW=Rect.Width()*Ratio,PH=Rect.Height()*Ratio;
    X+=(W-PW)*.5f;Y+=(H-PH)*.5f;
    FCanvasUVTri A,B;
    A.V0_Pos=FVector2D(OX+X*S,OY+Y*S);A.V1_Pos=FVector2D(OX+(X+PW)*S,OY+Y*S);A.V2_Pos=FVector2D(OX+(X+PW)*S,OY+(Y+PH)*S);
    A.V0_UV=FVector2D((Rect.Left+.1f)/Texture->GetSizeX(),(Rect.Top+.1f)/Texture->GetSizeY());A.V1_UV=FVector2D((Rect.Right-.1f)/Texture->GetSizeX(),A.V0_UV.Y);A.V2_UV=FVector2D(A.V1_UV.X,(Rect.Bottom-.1f)/Texture->GetSizeY());
    A.V0_Color=A.V1_Color=A.V2_Color=Tint;B=A;B.V1_Pos=A.V2_Pos;B.V1_UV=A.V2_UV;B.V2_Pos=FVector2D(A.V0_Pos.X,A.V2_Pos.Y);B.V2_UV=FVector2D(A.V0_UV.X,A.V2_UV.Y);
    FCanvasTriangleItem Item(TArray<FCanvasUVTri>{A,B},Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;
    if(auto* Material=AppearanceMID(Sheet,Variant*4,true,Variant,0)) {Item.MaterialRenderProxy=Material->GetRenderProxy();++AppearanceMaterialDrawCount;}
    Canvas->DrawItem(Item);++TexturedVisualCount;
}
void AMaledictionHUD::RigHead(int Class,int Cell,const FString& BodySheet,float X,float Y,float Height,float WidthScale,const CombatRig& Rig,FLinearColor Tint,bool Flip)
{
    const auto* Body=FindAppearanceBodyFrame(TCHAR_TO_UTF8(*BodySheet),Cell);
    const auto* Frame=FindAtlasFrame(TCHAR_TO_UTF8(*BodySheet),Cell);if(!Body||!Frame)return;
    const FString Sheet=U(AppearanceHeadAtlas(static_cast<ClassId>(Class)));
    const int Variant=FMath::Clamp(Head,0,AppearanceHeadCount-1),View=static_cast<int>(Body->View);
    const auto* HeadFrame=FindAppearanceHeadFrame(TCHAR_TO_UTF8(*Sheet),Variant,View);
    UTexture2D* Texture=Textures.FindRef(FName(*Sheet));if(!HeadFrame||!Texture||!Texture->GetResource())return;
    const float SourceScale=Body->HeadHeight/HeadFrame->ReferenceHeight;
    const float Angle=FMath::DegreesToRadians(Body->RotationDegrees),Cos=FMath::Cos(Angle),Sin=FMath::Sin(Angle);
    auto Vertex=[&](float PX,float PY) {
        const float HX=(PX-HeadFrame->NeckX)*SourceScale,HY=(PY-HeadFrame->NeckY)*SourceScale;
        const float BX=Body->NeckX+HX*Cos-HY*Sin,BY=Body->NeckY+HX*Sin+HY*Cos;
        const CombatVertex V=DeformCombatVertex(Rig,(BX-Frame->AnchorX)/Frame->ReferenceHeight*WidthScale*(Flip?-1.f:1.f),(Frame->AnchorY-BY)/Frame->ReferenceHeight);
        return FVector2D(OX+(X+V.X*Height)*S,OY+(Y-V.Y*Height)*S);
    };
    const auto& R=HeadFrame->Ink;TArray<FCanvasUVTri> Tris;
    auto UV=[&](float PX,float PY) {return FVector2D(FMath::Clamp(PX,R.Left+.1f,R.Right-.1f)/Texture->GetSizeX(),FMath::Clamp(PY,R.Top+.1f,R.Bottom-.1f)/Texture->GetSizeY());};
    auto Add=[&](float AX,float AY,float BX,float BY,float CX,float CY) {
        FCanvasUVTri T;T.V0_Pos=Vertex(AX,AY);T.V1_Pos=Vertex(BX,BY);T.V2_Pos=Vertex(CX,CY);T.V0_UV=UV(AX,AY);T.V1_UV=UV(BX,BY);T.V2_UV=UV(CX,CY);T.V0_Color=T.V1_Color=T.V2_Color=Tint;Tris.Add(T);
    };
    const int Columns=FMath::Max(1,FMath::CeilToInt(R.Width()/18.f)),Rows=FMath::Max(1,FMath::CeilToInt(R.Height()/18.f));
    for(int J=0;J<Rows;++J)for(int I=0;I<Columns;++I) {
        const float X0=R.Left+R.Width()*I/static_cast<float>(Columns),X1=R.Left+R.Width()*(I+1)/static_cast<float>(Columns);
        const float Y0=R.Top+R.Height()*J/static_cast<float>(Rows),Y1=R.Top+R.Height()*(J+1)/static_cast<float>(Rows);
        Add(X0,Y0,X1,Y0,X1,Y1);Add(X0,Y0,X1,Y1,X0,Y1);
    }
    FCanvasTriangleItem Item(Tris,Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;
    if(auto* Material=AppearanceMID(Sheet,Variant*4+View,true,Variant,View)) {Item.MaterialRenderProxy=Material->GetRenderProxy();++AppearanceMaterialDrawCount;}
    Canvas->DrawItem(Item);++TexturedVisualCount;++AppearanceHeadDrawCount;
    LastAppearanceVariant=Variant;LastAppearanceView=View;LastAppearanceHeadTriangles=Tris.Num();
    LastRigTriangleCount+=Tris.Num();CombatRenderWitness.TriangleCount+=Tris.Num();
}
void AMaledictionHUD::RigAtlas(const FString& Name,int Cell,float X,float Y,float Height,float WidthScale,const CombatRig& Rig,FLinearColor Tint,bool Flip,const CombatHeldPose* HeldPose,const CombatHeldItem* HeldItem)
{
    LastRigTriangleCount=0;LastRigCell=Cell;
    const auto* Complete=FindCompletePlayerBodyTexture(TCHAR_TO_UTF8(*Name));
    // Existing caller names still resolve the selected full-body source. This
    // covers inventory, legacy combat and diagnostic paths as well as creator.
    if(!Complete)for(int Class=0;Class<3;++Class) {
        const FString Stem=Class==0?TEXT("vampire"):Class==1?TEXT("werewolf"):TEXT("necromancer");
        if(Name==Stem+TEXT("_atlas")||Name==Stem+TEXT("_unarmed_atlas")) {
            Complete=FindCompletePlayerBody(static_cast<ClassId>(Class),Head,Name==Stem+TEXT("_unarmed_atlas"));break;
        }
    }
    if(Complete&&Cell>=0&&Cell<static_cast<int>(Complete->Count)) {
        const float Start=Cell?Complete->Frames[Cell-1].EndFraction:0,End=Complete->Frames[Cell].EndFraction;
        const AuthoredSelection Selection{Complete,&Complete->Frames[Cell],static_cast<unsigned>(Cell),(Start+End)*.5f,Start,End};
        if(AuthoredSprite(Selection,X,Y,Height,Tint,Flip)) {
            if(HeldItem)DrawCombatHeldItem(*HeldItem);
        }
        // A missing required complete source must fail review. Falling back
        // here would silently detach a template head from an unrelated body.
        return;
    }
    UTexture2D* Texture=Textures.FindRef(FName(*Name));
    const AtlasFrameLayout* Frame=FindAtlasFrame(TCHAR_TO_UTF8(*Name),Cell);
    if(!Frame||!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
    TArray<FCanvasUVTri> Tris;
    // A continuous grid per clean alpha patch retains the original painted
    // anatomy while shoulders, waist, neck and cloth have independent weights.
    auto Vertex=[&](float PX,float PY) {
        const float NX=(PX-Frame->AnchorX)/Frame->ReferenceHeight*WidthScale*(Flip?-1.f:1.f);
        const float NY=(Frame->AnchorY-PY)/Frame->ReferenceHeight;
        const CombatVertex V=DeformCombatVertex(Rig,NX,NY);
        return FVector2D(OX+(X+V.X*Height)*S,OY+(Y-V.Y*Height)*S);
    };
    float UVLeft=0,UVTop=0,UVRight=0,UVBottom=0;
    auto UVPoint=[&](float PX,float PY) {return FVector2D(FMath::Clamp(PX,UVLeft,UVRight)/Texture->GetSizeX(),FMath::Clamp(PY,UVTop,UVBottom)/Texture->GetSizeY());};
    auto Add=[&](float AX,float AY,float BX,float BY,float CX,float CY) {
        FCanvasUVTri Tri;Tri.V0_Pos=Vertex(AX,AY);Tri.V1_Pos=Vertex(BX,BY);Tri.V2_Pos=Vertex(CX,CY);
        Tri.V0_UV=UVPoint(AX,AY);Tri.V1_UV=UVPoint(BX,BY);Tri.V2_UV=UVPoint(CX,CY);
        Tri.V0_Color=Tri.V1_Color=Tri.V2_Color=Tint;Tris.Add(Tri);
    };
    for(unsigned I=0;I<Frame->PatchCount;++I) {
        const AtlasPixelRect& Patch=GetAtlasPatch(*Frame,I);
        UVLeft=Patch.Left+.02f;UVTop=Patch.Top+.02f;UVRight=Patch.Right-.02f;UVBottom=Patch.Bottom-.02f;
        const int Columns=FMath::Max(1,FMath::CeilToInt(Patch.Width()/18.f));
        const int Rows=FMath::Max(1,FMath::CeilToInt(Patch.Height()/18.f));
        for(int RY=0;RY<Rows;++RY)for(int RX=0;RX<Columns;++RX) {
            const float X0=Patch.Left+Patch.Width()*RX/static_cast<float>(Columns),X1=Patch.Left+Patch.Width()*(RX+1)/static_cast<float>(Columns);
            const float Y0=Patch.Top+Patch.Height()*RY/static_cast<float>(Rows),Y1=Patch.Top+Patch.Height()*(RY+1)/static_cast<float>(Rows);
            Add(X0,Y0,X1,Y0,X1,Y1);Add(X0,Y0,X1,Y1,X0,Y1);
        }
    }
    FCanvasTriangleItem Item(Tris,Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;
    const bool PlayerSheet=FindAppearanceBodyFrame(TCHAR_TO_UTF8(*Name),Cell)!=nullptr;
    if(PlayerSheet)if(auto* Material=AppearanceMID(Name,Cell)) {Item.MaterialRenderProxy=Material->GetRenderProxy();++AppearanceMaterialDrawCount;}
    Canvas->DrawItem(Item);
    CombatRenderWitness.TriangleCount+=Tris.Num();
    LastRigTriangleCount=Tris.Num();++TexturedVisualCount;
    if(PlayerSheet) {
        RigHead(Name.StartsWith(TEXT("vampire"))?0:Name.StartsWith(TEXT("werewolf"))?1:2,Cell,Name,X,Y,Height,WidthScale,Rig,Tint,Flip);
        if(HeldItem)DrawCombatHeldItem(*HeldItem);
        // Some recoil poses raise a painted hand in front of the forehead.
        // Keep those original fingers in front of the interchangeable head.
        if(const auto* Body=FindAppearanceBodyFrame(TCHAR_TO_UTF8(*Name),Cell)) {
            Tris.Reset();
            const int OriginalCount=Body->ForegroundRectCount;
            for(int RectIndex=0;RectIndex<OriginalCount+(HeldPose?HeldPose->ForegroundCount:0);++RectIndex) {
                const auto& Skin=RectIndex<OriginalCount?Body->ForegroundRects[RectIndex]:HeldPose->Foreground[RectIndex-OriginalCount];
                if(Skin.Width()<=0||Skin.Height()<=0)continue;
                UVLeft=Skin.Left+.02f;UVTop=Skin.Top+.02f;UVRight=Skin.Right-.02f;UVBottom=Skin.Bottom-.02f;
                const int NX=FMath::Max(1,FMath::CeilToInt(Skin.Width()/12.f)),NY=FMath::Max(1,FMath::CeilToInt(Skin.Height()/12.f));
                for(int J=0;J<NY;++J)for(int I=0;I<NX;++I) {
                    const float X0=Skin.Left+Skin.Width()*I/static_cast<float>(NX),X1=Skin.Left+Skin.Width()*(I+1)/static_cast<float>(NX);
                    const float Y0=Skin.Top+Skin.Height()*J/static_cast<float>(NY),Y1=Skin.Top+Skin.Height()*(J+1)/static_cast<float>(NY);
                    Add(X0,Y0,X1,Y0,X1,Y1);Add(X0,Y0,X1,Y1,X0,Y1);
                }
            }
            if(!Tris.IsEmpty()) {
                FCanvasTriangleItem Foreground(Tris,Texture->GetResource());Foreground.BlendMode=SE_BLEND_Translucent;
                if(auto* Material=AppearanceMID(Name,Cell,false,0,0,true)) {Foreground.MaterialRenderProxy=Material->GetRenderProxy();++AppearanceMaterialDrawCount;}
                Canvas->DrawItem(Foreground);LastRigTriangleCount+=Tris.Num();CombatRenderWitness.TriangleCount+=Tris.Num();++TexturedVisualCount;
            }
        }
    }
}
void AMaledictionHUD::DrawCombatHeldItem(const CombatHeldItem& HeldItem)
{
    if(!HeldItem.Atlas||HeldItem.Scale<=0)return;
    UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(HeldItem.Atlas)));
    if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
    const auto& Ink=HeldItem.Ink;const int NX=FMath::Max(1,FMath::CeilToInt(Ink.Width()/10.f)),NY=FMath::Max(1,FMath::CeilToInt(Ink.Height()/10.f));
    TArray<FCanvasUVTri> Triangles;
    auto ItemPosition=[&](float X,float Y){const auto P=SampleCombatHeldItemVertex(HeldItem,X,Y);return FVector2D(OX+P.X*S,OY+P.Y*S);};
    auto Add=[&](float AX,float AY,float BX,float BY,float CX,float CY){FCanvasUVTri Tri;
        Tri.V0_Pos=ItemPosition(AX,AY);Tri.V1_Pos=ItemPosition(BX,BY);Tri.V2_Pos=ItemPosition(CX,CY);
        auto UV=[&](float X,float Y){return FVector2D(FMath::Clamp(X,Ink.Left+.02f,Ink.Right-.02f)/Texture->GetSizeX(),FMath::Clamp(Y,Ink.Top+.02f,Ink.Bottom-.02f)/Texture->GetSizeY());};
        Tri.V0_UV=UV(AX,AY);Tri.V1_UV=UV(BX,BY);Tri.V2_UV=UV(CX,CY);
        Tri.V0_Color=Tri.V1_Color=Tri.V2_Color=FLinearColor(.90f,.88f,.84f,1);Triangles.Add(Tri);
    };
    for(int Y=0;Y<NY;++Y)for(int X=0;X<NX;++X) {
        const float X0=Ink.Left+Ink.Width()*X/static_cast<float>(NX),X1=Ink.Left+Ink.Width()*(X+1)/static_cast<float>(NX);
        const float Y0=Ink.Top+Ink.Height()*Y/static_cast<float>(NY),Y1=Ink.Top+Ink.Height()*(Y+1)/static_cast<float>(NY);
        Add(X0,Y0,X1,Y0,X1,Y1);Add(X0,Y0,X1,Y1,X0,Y1);
    }
    FCanvasTriangleItem Item(Triangles,Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;Canvas->DrawItem(Item);++TexturedVisualCount;
    CombatRenderWitness.HeldItem=true;CombatRenderWitness.HeldTriangles=Triangles.Num();
}
void AMaledictionHUD::ActorWitness(const FString& Id,const FString& State,const FString& Sheet,const CombatMotion& Motion,const CombatAnimationContext& Context,float X,float Y,float Height,float WidthScale,bool Flip,float WorldX,float WorldY)
{
    if(LastAuthoredDrawFrame==GFrameCounter&&LastAuthoredDrawWitness.Authored) {
        const auto* Complete=FindCompletePlayerBodyTexture(TCHAR_TO_UTF8(*LastAuthoredDrawWitness.AuthoredTexture));
        const int Cell=LastAuthoredDrawWitness.AuthoredFrameIndex;
        if(Complete&&Cell>=0&&Cell<static_cast<int>(Complete->Count)) {
            const float Start=Cell?Complete->Frames[Cell-1].EndFraction:0,End=Complete->Frames[Cell].EndFraction;
            const AuthoredSelection Selection{Complete,&Complete->Frames[Cell],static_cast<unsigned>(Cell),(Start+End)*.5f,Start,End};
            AuthoredActorWitness(Id,State,Selection,Context,X,Y,Height,Flip,WorldX,WorldY,Motion.Rig.WalkWeight);return;
        }
    }
    FActorRenderWitness W;W.Id=Id;W.State=State;W.Sheet=Sheet;W.Kind=static_cast<int>(Context.Kind);W.Player=Context.Player;
    W.Cell=LastRigCell;W.Triangles=LastRigTriangleCount;W.Textured=LastRigTriangleCount>0;
    W.Moving=Motion.Rig.WalkWeight>.001f;W.Speed=Motion.Rig.WalkWeight;W.WorldX=WorldX;W.WorldY=WorldY;W.ScreenX=X;W.ScreenY=Y;
    W.Visible=X+Height*.55f>0&&X-Height*.55f<1280&&Y>77&&Y-Height<646;
    auto Point=[&](float PX,float PY) {const CombatVertex V=DeformCombatVertex(Motion.Rig,PX*WidthScale*(Flip?-1.f:1.f),PY);return FVector2D(X+V.X*Height,Y-V.Y*Height);};
    auto Store=[](FVector2D P,float& PX,float& PY){PX=static_cast<float>(P.X);PY=static_cast<float>(P.Y);};
    Store(Point(-.13f,.04f),W.LeftFootX,W.LeftFootY);Store(Point(.13f,.04f),W.RightFootX,W.RightFootY);
    Store(Point(-.13f,.25f),W.LeftKneeX,W.LeftKneeY);Store(Point(.13f,.25f),W.RightKneeX,W.RightKneeY);
    Store(Point(0,.94f),W.HeadX,W.HeadY);
    const CombatVertex Hand=SampleSocialHand(Context,Motion.Rig,true,Flip,WidthScale),Rear=SampleSocialHand(Context,Motion.Rig,false,Flip,WidthScale);
    W.HandX=X+Hand.X*Height;W.HandY=Y-Hand.Y*Height;
    W.RearHandX=X+Rear.X*Height;W.RearHandY=Y-Rear.Y*Height;
    ActorRenderWitnesses.Add(W);
}
void AMaledictionHUD::CombatSprite(int Class,const CombatMotion& Motion,float X,float Y,float Height,FLinearColor Tint,const CombatHeldPose* HeldPose,const CombatHeldItem* HeldItem)
{
    Height*=ClassHeightScale(Class);
    const FString Name=HeldPose&&HeldPose->BodyAtlas?FString(UTF8_TO_TCHAR(HeldPose->BodyAtlas)):PlayerAtlasName(Class);
    const float WidthScale=1.f;
    // Pose changes are painted key poses; mesh interpolation supplies the
    // continuous motion between them without double-exposing two silhouettes.
    RigAtlas(Name,Motion.Cell,X,Y,Height,WidthScale,Motion.Rig,Tint*AppearanceColor(),false,HeldPose,HeldItem);
    CombatRenderWitness.Cell=Motion.Cell;CombatRenderWitness.NextCell=Motion.NextCell;
    CombatRenderWitness.PoseBlend=Motion.PoseBlend;CombatRenderWitness.Travel=Motion.Travel;
    CombatRenderWitness.Phase=Motion.Phase;CombatRenderWitness.ImpactPulse=Motion.ImpactPulse;
    const CombatVertex Hand=DeformCombatVertex(Motion.Rig,.29f,.55f),HeadAt=DeformCombatVertex(Motion.Rig,0,.94f);
    CombatRenderWitness.HandX=Hand.X;CombatRenderWitness.HandY=Hand.Y;
    CombatRenderWitness.HeadX=HeadAt.X;CombatRenderWitness.HeadY=HeadAt.Y;
}
void AMaledictionHUD::CombatEnemySprite(EnemyKind Kind,const CombatMotion& Motion,float X,float Y,float Height,FLinearColor Tint)
{
    const bool Additional=Kind==EnemyKind::Acolyte||Kind==EnemyKind::Infected;
    const int Col=Kind==EnemyKind::Guard?0:Kind==EnemyKind::Prisoner?1:Kind==EnemyKind::Boss?3:2;
    RigAtlas(Additional?TEXT("additional_enemies_atlas"):TEXT("enemies_atlas"),Motion.Cell*4+(Additional?(Kind==EnemyKind::Acolyte?0:1):Col),X,Y,Height,1,Motion.Rig,Tint);
}
void AMaledictionHUD::DrawHUD()
{
    Super::DrawHUD();if(!Canvas)return;
    LastHUDDrawFrame=GFrameCounter;
    CombatForecastDrawWitness=FCombatForecastRenderWitness();CombatForecastDrawWitness.DrawFrame=GFrameCounter;
    S=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);OX=(Canvas->SizeX-1280*S)*.5f;OY=(Canvas->SizeY-720*S)*.5f;Buttons.Reset();ActorRenderWitnesses.Reset();UntexturedPrimitiveCount=0;TexturedVisualCount=0;WorldDressingDrawCount=0;WorldDressingDrawBounds.Reset();AppearanceHeadDrawCount=0;AppearanceMaterialDrawCount=0;LastAppearanceHeadTriangles=0;
    float MouseX=0,MouseY=0;
    if(GetOwningPlayerController()->GetMousePosition(MouseX,MouseY)) {
        const FVector2D CurrentMouse(MouseX,MouseY);
        if(HaveUIMouse&&FVector2D::DistSquared(CurrentMouse,LastUIMouse)>1)MouseNavigation=true;
        LastUIMouse=CurrentMouse;HaveUIMouse=true;
    }
    R(-OX/S,-OY/S,Canvas->SizeX/S,Canvas->SizeY/S,FLinearColor(.004f,.006f,.01f,1));
    AuthoredPoseDrawWitnesses.Reset();
    if(Smoke&&SmokeAppearancePoseReview>=0) {DrawAppearancePoseReview();return;}
    if(Smoke&&SmokeAuthoredBankReview>=0) {DrawAuthoredPoseReview();return;}
    if(Smoke&&((SmokeAtlasReview>=0&&SmokeAtlasReview<6)||(SmokeAtlasReview>=7&&SmokeAtlasReview<=16))) {
        const TCHAR* Sheets[]={TEXT("vampire_atlas"),TEXT("werewolf_atlas"),TEXT("necromancer_atlas"),TEXT("enemies_atlas"),TEXT("additional_enemies_atlas"),TEXT("prison_props_atlas"),TEXT("vampire_unarmed_atlas"),TEXT("werewolf_unarmed_atlas"),TEXT("necromancer_unarmed_atlas")};
        const bool WorldSheet=SmokeAtlasReview>=10;
        const FString Sheet=WorldSheet?U(WorldActorSheetNames[SmokeAtlasReview-10]):Sheets[SmokeAtlasReview>=7?SmokeAtlasReview-1:SmokeAtlasReview];
        T(TEXT("NATIVE SPRITE REVIEW  /  ")+Sheet,24,15,23,Ivory);
        T(TEXT("All sixteen poses use the game's texture alpha, patch bounds and foot anchors."),24,46,14,Muted);
        for(int I=0;I<16;++I) {
            const float X=24+(I%4)*310.f,Y=75+(I/4)*158.f;
            R(X,Y,294,147,FLinearColor(.012f,.019f,.026f,1));L(X,Y+147,X+294,Y+147,Gold*.3f);
            for(int G=0;G<7;++G)for(int H=0;H<3;++H)if((G+H)%2)R(X+G*42,Y+H*42,42,42,FLinearColor(.018f,.026f,.034f,1));
            T(FString::Printf(TEXT("Pose %02d"),I),X+7,Y+6,13,Gold);
            if(WorldSheet) {
                const CombatAnimationContext Context{ClassId::Vampire,EnemyKind::Guard,false,false};
                const CombatMotion Idle=SampleCombatIdle(Context,.5f,0,false);
                RigAtlas(Sheet,I,X+147,Y+145,125,1,Idle.Rig,FLinearColor::White);
                FActorRenderWitness W;W.Id=FString::Printf(TEXT("world_pose_%02d"),I);W.Sheet=Sheet;W.Cell=I;
                W.Textured=LastRigTriangleCount>0;W.Triangles=LastRigTriangleCount;W.Visible=true;ActorRenderWitnesses.Add(W);
            } else Atlas(Sheet,I,X+85,Y+17,124,124,FLinearColor::White);
        }
        return;
    }
    if(Smoke&&SmokeAtlasReview==6) {
        T(TEXT("NATIVE CHARACTER SCALE & FACE DETAIL REVIEW"),30,20,25,Ivory);
        T(TEXT("Shared ground line, approved male class bodies and painted head variants."),30,56,16,Muted);
        const int OldBuild=Build,OldHead=Head,OldEye=Eye,OldAccent=Accent,OldTone=Complexion;
        Build=1;Head=0;Eye=0;Accent=0;Complexion=0;
        L(30,548,1250,548,Gold*.4f);
        Sprite(0,0,145,545,300);Sprite(1,0,390,545,300);Sprite(2,0,640,545,300);
        EnemySprite(EnemyKind::Guard,0,870,545,265);EnemySprite(EnemyKind::Boss,0,1110,545,385);
        const TCHAR* Names[]={TEXT("Vampire"),TEXT("Werewolf"),TEXT("Necromancer"),TEXT("Gaoler"),TEXT("The Unchained")};
        const float Centers[]={145,390,640,870,1110};
        for(int I=0;I<5;++I)Center(Names[I],Centers[I],585,22,I==4?Crimson*1.7f:Ivory);
        Wrap(TEXT("The necromancer stays human-sized; the werewolf is broader. The Unchained towers over the cast."),45,651,1190,18,Gold);
        Build=OldBuild;Head=OldHead;Eye=OldEye;Accent=OldAccent;Complexion=OldTone;
        return;
    }
    switch(Screen) {
        case EDemoScreen::Main:DrawMain();break;
        case EDemoScreen::Creation:DrawCreation();break;
        case EDemoScreen::Explore:DrawWorld();break;
        case EDemoScreen::Intro:DrawIntro();break;
        case EDemoScreen::Combat:DrawCombat();break;
        case EDemoScreen::Ending:DrawEnding();break;
        default:DrawWorld();DrawOverlay();break;
    }
    if(ToastTime>0) {
        // Combat feedback shares DrawCombat's caption area; a second toast
        // would cover the current action/dialogue and the fighters' feet.
        if(Screen==EDemoScreen::Combat) {}
        else if(Screen==EDemoScreen::Inventory) {
            // Keep item feedback below the heading and above the three columns.
            Panel(210,116,760,30);
            float Width=0,Height=0;UFont* Font=FontFor(16);GetTextSize(Toast,Width,Height,Font,16*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight()));
            Center(Toast,590,121,FMath::Min(16.f,16.f*720.f/FMath::Max(1.f,Width)),Ivory);
        }
        else {Panel(210,92,760,65);Wrap(Toast,230,104,720,16,Ivory);}
    }
    if(DialogueTime>0&&Subtitles&&(Screen==EDemoScreen::Explore||Screen==EDemoScreen::Ending)) {
        const float Y=Screen==EDemoScreen::Ending?303.f:500.f;
        Panel(160,Y,960,122,true);T(Speaker,188,Y+14,15,Gold);Wrap(Dialogue,188,Y+41,904,20,Ivory);
    }
    float Fade=ScreenTime<.25f?(1-ScreenTime/.25f):0;if(Fade>0)R(0,0,1280,720,FLinearColor(0,0,0,Fade));
    if(!SaveFailureNotice.IsEmpty()) {
        Panel(160,72,960,78,true);
        const bool CanRetry=Screen==EDemoScreen::Explore||Screen==EDemoScreen::Pause;
        Wrap(SaveFailureNotice,180,84,CanRetry?720.f:920.f,16,Ivory);
        if(CanRetry)Button(TEXT("retry_save"),TEXT("Retry save"),930,91,170,38);
    }
}
void AMaledictionHUD::DrawAuthoredPoseReview()
{
    unsigned Count=0;const AuthoredBank* Banks=AuthoredBanks(Count);
    if(SmokeAuthoredBankReview<0||static_cast<unsigned>(SmokeAuthoredBankReview)>=Count)return;
    const auto& Bank=Banks[SmokeAuthoredBankReview];if(!ValidAuthoredBank(Bank)||Bank.Count>16)return;
    T(TEXT("COMPLETE PAINTED FRAME REVIEW  /  ")+U(Bank.TextureName),24,15,23,Ivory);
    T(SmokeAuthoredUntintedReview?TEXT("Untinted source-colour calibration / actual white MID skin and cloth / rigid source frames")
        :FString::Printf(TEXT("Head %d / tone %d / cloth %d  /  complete source frames, rigid geometry"),SmokeAuthoredHeadReview,Complexion,Accent),24,48,14,Muted);
    const int Rows=(static_cast<int>(Bank.Count)+3)/4;const float RowHeight=625.f/Rows;
    float Height=FMath::Min(240.f,RowHeight-45.f);
    for(unsigned I=0;I<Bank.Count;++I) {
        const auto& F=Bank.Frames[I].Sprite;
        const float HalfWidth=FMath::Max(FMath::Abs(F.Ink.Left-F.AnchorX),FMath::Abs(F.Ink.Right-F.AnchorX));
        const float Above=FMath::Max(1.f,F.AnchorY-F.Ink.Top);
        Height=FMath::Min(Height,FMath::Min(135.f*F.ReferenceHeight/FMath::Max(1.f,HalfWidth),(RowHeight-45.f)*F.ReferenceHeight/Above));
    }
    for(unsigned I=0;I<Bank.Count;++I) {
        const float X=24+(I%4)*310.f,Y=79+(I/4)*RowHeight;
        R(X,Y,294,RowHeight-8,FLinearColor(.012f,.019f,.026f,1));L(X,Y+RowHeight-8,X+294,Y+RowHeight-8,Gold*.3f);
        T(FString::Printf(TEXT("Frame %02u  /  end %.3f"),I,Bank.Frames[I].EndFraction),X+7,Y+6,13,Gold);
        const float Start=I?Bank.Frames[I-1].EndFraction:0;
        const AuthoredSelection Selection{&Bank,&Bank.Frames[I],I,(Start+Bank.Frames[I].EndFraction)*.5f,Start,Bank.Frames[I].EndFraction};
        CombatRenderWitness=FCombatRenderWitness();
        AuthoredSprite(Selection,X+147,Y+RowHeight-14,Height,FLinearColor::White);
        AuthoredPoseDrawWitnesses.Add(CombatRenderWitness);
    }
}
void AMaledictionHUD::DrawAppearancePoseReview()
{
    const int Index=FMath::Clamp(SmokeAppearancePoseReview,0,23),Class=Index/8,Variant=Index%4;
    const bool Unarmed=(Index/4)%2!=0;
    const FString Stem=Class==0?TEXT("vampire"):Class==1?TEXT("werewolf"):TEXT("necromancer");
    const FString Sheet=Stem+(Unarmed?TEXT("_unarmed_atlas"):TEXT("_atlas"));
    const int PreviousHead=Head,PreviousTone=Complexion,PreviousCloth=Accent,PreviousBuild=Build;
    Head=Variant;Complexion=0;Accent=0;Build=1;
    T(TEXT("NATIVE APPROVED HEAD / BODY POSE REVIEW"),24,12,22,Ivory);
    T(FString::Printf(TEXT("%s / %s / head %d: %s / actual textured character poses"),*Stem,
        Unarmed?TEXT("unarmed"):TEXT("armed"),Variant,*U(AppearanceHeadName(static_cast<ClassId>(Class),Variant))),24,43,14,Gold);
    const CombatAnimationContext Context{static_cast<ClassId>(Class),EnemyKind::Guard,true,false};
    const CombatMotion Idle=SampleCombatIdle(Context,.5f,0,false);
    for(int Cell=0;Cell<16;++Cell) {
        const float X=24+(Cell%4)*310.f,Y=72+(Cell/4)*158.f;
        R(X,Y,294,149,FLinearColor(.010f,.015f,.021f,1));
        T(FString::Printf(TEXT("Pose %02d"),Cell),X+8,Y+5,13,Gold);
        const int BeforeHeads=AppearanceHeadDrawCount,BeforeMaterials=AppearanceMaterialDrawCount;
        RigAtlas(Sheet,Cell,X+147,Y+145,125*ClassHeightScale(Class),1,Idle.Rig,FLinearColor::White,false);
        if(const auto* Complete=FindCompletePlayerBody(static_cast<ClassId>(Class),Variant,Unarmed)) {
            const float Start=Cell?Complete->Frames[Cell-1].EndFraction:0,End=Complete->Frames[Cell].EndFraction;
            const AuthoredSelection Selection{Complete,&Complete->Frames[Cell],static_cast<unsigned>(Cell),(Start+End)*.5f,Start,End};
            AuthoredActorWitness(FString::Printf(TEXT("pose_%02d"),Cell),FString::FromInt(Variant),Selection,Context,X+147,Y+145,125*ClassHeightScale(Class),false);
            continue;
        }
        FActorRenderWitness Witness;Witness.Id=FString::Printf(TEXT("pose_%02d"),Cell);Witness.Sheet=Sheet;Witness.Cell=Cell;
        Witness.State=FString::FromInt(LastAppearanceVariant);Witness.Kind=LastAppearanceView;Witness.Triangles=LastAppearanceHeadTriangles;
        Witness.Textured=AppearanceMaterialDrawCount-BeforeMaterials>=2;
        Witness.Visible=AppearanceHeadDrawCount-BeforeHeads==1&&LastAppearanceHeadTriangles>0;
        Witness.Player=true;Witness.ScreenX=X+147;Witness.ScreenY=Y+145;
        ActorRenderWitnesses.Add(Witness);
    }
    Head=PreviousHead;Complexion=PreviousTone;Accent=PreviousCloth;Build=PreviousBuild;
}
void AMaledictionHUD::DrawBackdrop()
{
    Picture(TEXT("menu_background"),0,0,1280,720);
    R(0,0,1280,720,FLinearColor(.002f,.004f,.008f,.22f));
    for(int I=0;I<22;++I) {float X=FMath::Fmod(I*137.f+Time*(2+I%3),1280.f),Y=FMath::Fmod(I*93.f+Time*5,720.f);Disc(X,Y,1,FLinearColor(.5f,.3f,.10f,.24f));}
}
void AMaledictionHUD::DrawMain()
{
    DrawBackdrop();
    for(int I=0;I<18;++I)R(I*35.f,0,35,720,FLinearColor(0,0,0,.60f*(1-I/18.f)));
    Frame(26,26,1228,668);
    Gothic(TEXT("Malediction"),65,100,91,FLinearColor(.89f,.77f,.55f,1));
    Rule(87,218,394,Gold);Sigil(284,218,6,Crimson*1.6f);
    Center(TEXT("B L A C K T H O R N   G A O L"),283,239,19,Ivory);
    Center(TEXT("Some curses are born beyond the shore."),283,281,18,Muted);
    Button(TEXT("new"),TEXT("New Game"),108,342,350,48);
    Button(TEXT("continue"),TEXT("Continue"),108,404,350,48,IFileManager::Get().FileExists(*SavePath()));
    Button(TEXT("settings"),TEXT("Settings"),108,466,350,48);
    Button(TEXT("quit"),TEXT("Quit"),108,528,350,48);
    Center(TEXT("Mouse: choose  |  Arrows + Enter: confirm"),283,616,16,Ivory);
    Center(TEXT("A solitary escape. Three curses. One chance."),283,650,16,Gold);
    T(TEXT("CHAPTER I"),1080,648,17,Gold);
}
void AMaledictionHUD::DrawCreation()
{
    DrawBackdrop();R(0,0,1280,720,FLinearColor(.002f,.004f,.006f,.60f));
    Frame(14,14,1252,692);Rule(34,124,1212,Gold);
    // Reserve the title's full 62.4-pixel font line plus its 3-pixel shadow:
    // its descender ends before 88, leaving ten pixels above the subtitle.
    Gothic(TEXT("Choose Your Curse"),410,22,48,Ivory);
    Center(TEXT("SAME BLOOD  /  DIFFERENT CHAINS"),640,98,14,Gold);
    const TCHAR* Names[]={TEXT("Vampire"),TEXT("Werewolf"),TEXT("Necromancer")};
    const TCHAR* Blurbs[]={TEXT("Beauty in hunger"),TEXT("Rage finds freedom"),TEXT("The dead remember")};
    const ClassId Class=static_cast<ClassId>(SelectedClass);
    for(int I=0;I<3;++I) {
        const float Y=134+I*145.f;const bool Selected=I==SelectedClass;
        Button(FString::Printf(TEXT("class%d"),I),TEXT(""),35,Y,296,130);
        HeadPortrait(I,Selected?Head:CreationHeads[I],42,Y+9,109,110,Selected?FLinearColor::White:FLinearColor(.55f,.55f,.55f,1));
        T(Names[I],160,Y+34,22,Ivory);
        T(Blurbs[I],160,Y+81,15,Selected?Gold:Muted);
    }
    const TCHAR* Descriptions[]={TEXT("Frail, swift, merciless. Strong damage and feeding powers sustain a life stolen from others."),TEXT("Broad and hard to kill. Endure the first blow, then turn gathering Rage into a brutal reply."),TEXT("A frail scholar of the grave. More spells, stolen life and chains that deny an enemy's turn.")};
    Wrap(Descriptions[SelectedClass],46,586,277,17,Ivory);
    Panel(352,133,424,523,true);Picture(TEXT("menu_background"),357,138,414,513,FLinearColor(.28f,.28f,.28f,1));
    R(357,138,414,49,FLinearColor(.006f,.009f,.012f,.85f));
    Center(Names[SelectedClass],564,148,26,Ivory);
    Oval(564,596,114,20,FLinearColor(0,0,0,.8f),true);
    Sprite(SelectedClass,0,564,601,395);
    R(357,605,414,46,FLinearColor(.006f,.009f,.012f,.94f));
    Bar(TEXT("Health"),static_cast<float>(Combat.Player.Health),static_cast<float>(Combat.Player.MaxHealth),367,609,180,Crimson);
    Bar(U(ResourceName(Class)),static_cast<float>(Combat.Player.Resource),static_cast<float>(Combat.Player.MaxResource),572,609,180,ClassColor());
    Center(TEXT("Your possessions were taken. You begin unarmed."),564,674,15,Gold);
    Panel(796,133,449,478,true);T(TEXT("THE CONDEMNED"),815,145,17,Gold);
    Button(TEXT("name"),Naming?CharacterName+TEXT("|"):TEXT("Name: ")+CharacterName,815,174,410,38);
    T(TEXT("Head"),818,232,17,Gold);
    for(int I=0;I<AppearanceHeadCount;++I) {
        const float X=817+I*103.f;
        Button(FString::Printf(TEXT("head_%d"),I),TEXT(""),X,259,98,94);
        HeadPortrait(SelectedClass,I,X+10,267,78,78);
    }
    T(U(AppearanceHeadName(Class,Head)),818,361,16,Ivory);
    const auto EyeColor=AppearanceEyeColor(Class);
    T(TEXT("Male  /  ")+U(AppearanceEyeName(Class))+TEXT(" eyes"),818,387,14,FLinearColor(EyeColor.R,EyeColor.G,EyeColor.B,1));
    T(SelectedClass==1?TEXT("Fur tone"):TEXT("Skin tone"),818,416,17,Gold);
    for(int I=0;I<AppearanceToneCount;++I) {
        const float X=817+I*138.f;
        Button(FString::Printf(TEXT("tone_%d"),I),TEXT(""),X,443,131,34);
        AppearanceSwatch(I,true,X+8,450,24,20);
        T(U(AppearanceToneName(Class,I)),X+40,452,13,Ivory);
    }
    T(TEXT("Cloth"),818,492,17,Gold);
    for(int I=0;I<AppearanceClothCount;++I) {
        const float X=817+(I%3)*138.f,Y=519+(I/3)*38.f;
        Button(FString::Printf(TEXT("accent_%d"),I),TEXT(""),X,Y,131,32);
        AppearanceSwatch(I,false,X+8,Y+6,24,20);
        T(U(AppearanceClothName(Class,I)),X+40,Y+8,12,Ivory);
    }
    Button(TEXT("back"),TEXT("Back"),40,676,210,30);
    Button(TEXT("start"),TEXT("Enter the Gaol"),815,637,410,58);
}
void AMaledictionHUD::DrawIntro()
{
    Buttons.Reset();
    if(StoryBeatIndex<0||StoryBeatIndex>=static_cast<int>(StoryBeats.size()))return;
    const auto& Beat=StoryBeats[static_cast<size_t>(StoryBeatIndex)];
    // Four separate paintings share a source sheet. Tiny inset excludes seams;
    // no actor rigs, detached heads, foreground cage or world HUD enter the scene.
    const int Painting=StoryPaintingPanel(Beat,StoryBeatTime,StoryBeatDuration);
    StoryRenderedTexture=U(Beat.Texture);StoryRenderedPanel=Painting;
    PictureRegion(U(Beat.Texture),0,0,1280,720,(Painting%2)*.5f+.001f,(Painting/2)*.5f+.001f,.498f,.498f,FLinearColor::White*Brightness);
    Panel(0,0,1280,56);Rule(20,55,1240,Gold*.6f);
    T(U(Beat.Title),30,17,21,Gold);
    T(FString::Printf(TEXT("%d / %d"),StoryBeatIndex+1,static_cast<int>(StoryBeats.size())),1195,20,16,Muted);
    Panel(0,583,1280,137);Rule(20,584,1240,Gold*.6f);
    if(Subtitles){T(U(Beat.Speaker),30,599,15,Gold);Wrap(U(Beat.Text),30,624,1220,20,Ivory);}
    Button(TEXT("story_skip"),TEXT("Esc / B: skip chapter"),29,681,257,29);
    Button(TEXT("story_next"),TEXT("Enter / A: next picture"),978,681,274,29);
}
void AMaledictionHUD::DrawWorld(bool Cinematic)
{
    const Room& Map=WorldRooms()[static_cast<size_t>(Area)];
    const char* MapKey=MapArtTextureName(Area);
    const FString MapArt=MapKey?U(MapKey):FString();
    UTexture2D* MapPainting=Textures.FindRef(FName(*MapArt));
    const bool HasMapArt=MapPainting&&MapPainting->GetResource()&&MapPainting->GetResource()->TextureRHI.IsValid()
        &&MapPainting->GetSizeX()==MapArtPixelWidth&&MapPainting->GetSizeY()==MapArtPixelHeight
        &&Map.Width==MapArtRoomColumns&&Map.Height==MapArtRoomRows;
    const float WorldZoom=64.f/44.f;FVector2D View=Camera;
    const auto InteriorCutaway=SelectWorldInteriorCutaway(Map,Area,static_cast<float>(Position.X),static_cast<float>(Position.Y),Flags.Contains(TEXT("riot")),Flags.Contains(TEXT("cell_open")));
    if(Cinematic)View=FVector2D(17,13);
    auto Project=[View](float X,float Y) {const auto P=ProjectWorldPoint(X,Y,static_cast<float>(View.X),static_cast<float>(View.Y));return FVector2D(P.X,P.Y);};
    auto Quad=[&](const FString& Name,FVector2D A,FVector2D B,FVector2D C,FVector2D D,AtlasUV UV,FLinearColor Tint) {
        UTexture2D* Texture=Textures.FindRef(FName(*Name));if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
        FCanvasUVTri First,Second;
        auto Pixel=[&](FVector2D P){return FVector2D(OX+P.X*S,OY+P.Y*S);};
        First.V0_Pos=Pixel(A);First.V1_Pos=Pixel(B);First.V2_Pos=Pixel(C);
        First.V0_UV=FVector2D(UV.U,UV.V);First.V1_UV=FVector2D(UV.U+UV.Width,UV.V);First.V2_UV=FVector2D(UV.U+UV.Width,UV.V+UV.Height);
        First.V0_Color=First.V1_Color=First.V2_Color=Tint;
        Second=First;Second.V1_Pos=Pixel(C);Second.V1_UV=First.V2_UV;Second.V2_Pos=Pixel(D);Second.V2_UV=FVector2D(UV.U,UV.V+UV.Height);
        FCanvasTriangleItem Item(TArray<FCanvasUVTri>{First,Second},Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;Canvas->DrawItem(Item);++TexturedVisualCount;
    };
    auto CandleGlow=[&](float X,float Y,float Radius,float Flicker) {
        UTexture2D* Texture=Textures.FindRef(TEXT("candle_bloom"));if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
        DrawTexture(Texture,OX+(X-Radius)*S,OY+(Y-Radius*.55f)*S,Radius*2*S,Radius*1.1f*S,
            0,0,1,1,FLinearColor(.78f,.63f,.44f,.25f*Flicker*Brightness),BLEND_Translucent);
        ++TexturedVisualCount;
    };
    struct FWallDraw {int X,Y;Tile Kind;};TArray<FWallDraw> Walls;
    for(int Y=0;Y<Map.Height;++Y)for(int X=0;X<Map.Width;++X) {
        const FVector2D A=Project(static_cast<float>(X),static_cast<float>(Y)),B=Project(X+1.f,static_cast<float>(Y)),C=Project(X+1.f,Y+1.f),D=Project(static_cast<float>(X),Y+1.f);
        if(B.X< -150||D.X>1430||C.Y< -160||A.Y>900)continue;
        Tile V=TileAt(Map,X,Y);
        if(!TileIsBuilt(V))continue;
        if(Area==0&&!Flags.Contains(TEXT("riot"))&&IsOpeningCellDoorway(X,Y))V=Tile::Bars;
        int Cell=0;
        switch(V) {case Tile::Wall:Cell=TileAt(Map,X,Y+1)!=Tile::Wall?(X%7==3?6:4):5;break;case Tile::Bars:Cell=8;break;case Tile::Wood:Cell=9;break;case Tile::Blood:Cell=3;break;case Tile::Rubble:Cell=13;break;case Tile::Ritual:Cell=0;break;default:Cell=(X*13+Y*7)%17==0?2:(X+Y)%7==0?1:0;}
        if(V==Tile::Wall) {Walls.Add({X,Y,V});continue;}
        if(V==Tile::Bars)Walls.Add({X,Y,V});
        if(V==Tile::Wood) {
            // Real plank artwork follows the authoritative mess/workshop footprint.
            // Four adjacent cells form one continuous painted timber panel.
            const float U=(314.f+(X%4)*78.f)/1254.f,VY=(628.f+(Y%4)*78.f)/1254.f;
            const float Shade=.47f*Brightness;
            Quad(TEXT("prison_tiles_atlas"),A,B,C,D,{U,VY,78.f/1254.f,78.f/1254.f},FLinearColor(Shade,Shade*.94f,Shade*.86f,1));
        } else if(HasMapArt) {
            const MapArtUV UV=MapFloorMaterialUV(Area,X,Y);const float Shade=.30f*Brightness;
            Quad(MapArt,A,B,C,D,{UV.U,UV.V,UV.Width,UV.Height},FLinearColor(Shade,Shade,Shade,1));
        }else {
            const float Shade=.35f*Brightness;Quad(TEXT("prison_tiles_atlas"),A,B,C,D,{(Cell%4)*.25f,(Cell/4)*.25f,.25f,.25f},FLinearColor(Shade*.86f,Shade*.93f,Shade,1));
        }
        for(const auto& Dressing:WorldGroundDressing) {
            AtlasUV UV;
            if(WorldGroundTileUV(Map,Dressing,Area,X,Y,Flags.Contains(TEXT("riot")),UV)) {
                const float Shade=.65f*Brightness;
                Quad(UTF8_TO_TCHAR(WorldGroundDressingTexture(Dressing)),A,B,C,D,{UV.U,UV.V,UV.Width,UV.Height},FLinearColor(Shade,Shade,Shade,Dressing.Opacity));
            }
        }
    }
    auto WallSconce=[&](const FWallDraw& W,bool East,float Reveal) {
        const WallFixtureFace Face=East?WallFixtureFace::East:WallFixtureFace::South;
        bool Mounted=false;
        for(const auto& Fixture:WallFixtures)if(Fixture.Area==Area&&Fixture.X==W.X&&Fixture.Y==W.Y&&Fixture.Face==Face&&WallFixtureHasMasonry(Map,Fixture)){Mounted=true;break;}
        if(!Mounted||Reveal>=.99f)return;
        UTexture2D* Texture=Textures.FindRef(TEXT("wall_sconce"));
        if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid()||Texture->GetSizeX()!=WallSconceWidth||Texture->GetSizeY()!=WallSconceHeight)return;
        const FVector2D Ground=East?Project(W.X+1.f,W.Y+.5f):Project(W.X+.5f,W.Y+1.f);
        const WallSconceView View=SconceView(Face);
        const auto& Ink=View.Ink;
        const float Height=54.f*WorldZoom,Scale=Height/(Ink.Bottom-Ink.Top);
        const float MountY=static_cast<float>(Ground.Y)-98.f*WorldZoom*.58f;
        const float Left=static_cast<float>(Ground.X)-(View.MountX-Ink.Left)*Scale;
        const float Top=MountY-(View.MountY-Ink.Top)*Scale;
        const float Width=(Ink.Right-Ink.Left)*Scale;
        const float Alpha=1.f-Reveal;
        DrawTexture(Texture,OX+Left*S,OY+Top*S,Width*S,Height*S,
            Ink.Left/static_cast<float>(WallSconceWidth),Ink.Top/static_cast<float>(WallSconceHeight),
            (Ink.Right-Ink.Left)/static_cast<float>(WallSconceWidth),(Ink.Bottom-Ink.Top)/static_cast<float>(WallSconceHeight),
            FLinearColor(.95f*Brightness,.92f*Brightness,.85f*Brightness,Alpha),BLEND_Translucent);
        ++TexturedVisualCount;
        const float FlameX=static_cast<float>(Ground.X)+(View.FlameX-View.MountX)*Scale;
        const float FlameY=MountY+(View.FlameY-View.MountY)*Scale;
        CandleGlow(FlameX,FlameY,25.f*WorldZoom,(.90f+.06f*FMath::Sin(Time*3.7f+W.X))*Alpha);
    };

    auto DrawWall=[&](const FWallDraw& W) {
        const int X=W.X,Y=W.Y;const bool Bars=W.Kind==Tile::Bars;
        const FVector2D A=Project(static_cast<float>(X),static_cast<float>(Y)),B=Project(X+1.f,static_cast<float>(Y)),C=Project(X+1.f,Y+1.f),D=Project(static_cast<float>(X),Y+1.f);
        const float Reveal=ShouldLowerWorldInteriorFace(Map,Area,InteriorCutaway,X,Y)?InteriorCutaway.Reveal:0.f;
        const bool FullSupport=ShouldKeepFullHeightInteriorPost(Map,Area,InteriorCutaway,X,Y);
        const float FullH=(Bars?94.f:98.f)*WorldZoom,H=FMath::Lerp(FullH,32.f*WorldZoom,Reveal);
        const FVector2D Up(0,-H);const float Light=(Bars?.56f:.62f)*Brightness;
        if(Bars) {
            // Fixed railings have actual transparent gaps. The six occupied
            // cell thresholds use a separate hinged door leaf with a lock.
            if(Area==0&&IsOpeningCellDoorway(X,Y))
                Quad(TEXT("prison_props_atlas"),D+Up,C+Up,C,D,{54.f/1254.f,345.f/1254.f,203.f/1254.f,262.f/1254.f},FLinearColor(Light*.86f,Light*.93f,Light,1));
            else
                Quad(TEXT("iron_bar_panel"),D+Up,C+Up,C,D,{249.f/1254.f,111.f/1254.f,753.f/1254.f,1035.f/1254.f},FLinearColor(Light*.86f,Light*.93f,Light,1));
            return;
        }
        const auto Wall=SampleWorldWallPresentation(Map,Area,X,Y,1);
        auto Face=Wall.FaceUV();if(!Wall.Niche)Face.Width*=.5f;
        const float Ratio=H/FullH;Face.V+=Face.Height*(1-Ratio);Face.Height*=Ratio;
        if(Wall.Flip) {Face.U+=Face.Width;Face.Width=-Face.Width;}
        auto MasonryFace=[&](FVector2D FaceStart,FVector2D FaceEnd,bool East,FLinearColor Tint) {
            // Walls follow their actual collision footprint. A battle-scene
            // painting contains false cells/doors and must never skin masonry.
            Quad(TEXT("prison_tiles_atlas"),FaceStart+Up,FaceEnd+Up,FaceEnd,FaceStart,Face,Tint);
            auto Exposed=[&](int TX,int TY) {return TileAt(Map,TX,TY)==Tile::Wall&&TileAt(Map,TX+(East?1:0),TY+(East?0:1))!=Tile::Wall;};
            auto StonePost=[&](float Left,float Right) {const auto PostLeft=FMath::Lerp(FaceStart,FaceEnd,Left),PostRight=FMath::Lerp(FaceStart,FaceEnd,Right);
                // Keep the actual narrow stone supports while revealing the
                // room's front face. A full-width jamb hid the whole small cell.
                auto Post=Wall.PostUV();const FVector2D PostUp(0,-(FullSupport?FullH:H));
                if(!FullSupport){Post.V+=Post.Height*(1-Ratio);Post.Height*=Ratio;}
                Quad(TEXT("prison_tiles_atlas"),PostLeft+PostUp,PostRight+PostUp,PostRight,PostLeft,Post,FLinearColor(.53f,.54f,.55f,1)*Brightness);
                if(FullSupport&&Reveal>0) {
                    const FVector2D Inward=(East?A-B:A-D)*.20f;const auto PostCap=WorldWallTopUV();
                    Quad(TEXT("prison_tiles_atlas"),PostLeft+PostUp+Inward,PostRight+PostUp+Inward,PostRight+PostUp,PostLeft+PostUp,PostCap,FLinearColor(.40f,.43f,.46f,1)*Brightness);
                }
            };
            const float PostWidth=FullSupport?.20f:.12f;
            if(!Exposed(X-(East?0:1),Y-(East?1:0)))StonePost(0,PostWidth);
            if(!Exposed(X+(East?0:1),Y+(East?1:0)))StonePost(1-PostWidth,1);
        };
        if(TileAt(Map,X+1,Y)!=Tile::Wall){MasonryFace(B,C,true,FLinearColor(Light*.70f,Light*.77f,Light*.84f,1));WallSconce(W,true,Reveal);}
        if(TileAt(Map,X,Y+1)!=Tile::Wall){MasonryFace(D,C,false,FLinearColor(Light*.86f,Light*.93f,Light,1));WallSconce(W,false,Reveal);}
        const auto Cap=WorldWallTopUV();Quad(TEXT("prison_tiles_atlas"),A+Up,B+Up,C+Up,D+Up,Cap,FLinearColor(Light*.63f,Light*.68f,Light*.73f,1));
    };
    const Prop* LabelProp=nullptr;float LabelDistance=2.1f;
    for(const auto& P:Map.Props) {
        if(P.AtlasCell==0||P.Hint.empty()||((P.Id=="cell_key"||P.Id.find("riot_corpse_")==0)&&!Flags.Contains(TEXT("riot"))))continue;
        if(P.Id=="cell_key"&&Flags.Contains(TEXT("cell_key")))continue;
        const FVector2D At=Project(P.X,P.Y);const float X=static_cast<float>(At.X),Y=static_cast<float>(At.Y),Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(P.X,P.Y)));
        if(X<86||X>1194||Y<150||Y>646)continue;
        if(P.Id=="cell_key"&&Flags.Contains(TEXT("riot"))&&Distance<=2.15f) {LabelProp=&P;break;}
        if(Distance<LabelDistance&&HasInteractionLine(Map,static_cast<float>(Position.X),static_cast<float>(Position.Y),P.X,P.Y,Flags.Contains(TEXT("cell_open")))) {LabelProp=&P;LabelDistance=Distance;}
    }
    // Source-ground contacts were measured on the painted furniture, rather
    // than treating the bottom of its transparent canvas as its floor centre.
    const FVector2D PropGroundContacts[]={FVector2D(112,180),FVector2D(462,204.5),FVector2D(789,271),FVector2D(1101,267),FVector2D(160,602),FVector2D(475,599),FVector2D(785,591),FVector2D(1096,518),FVector2D(163,894),FVector2D(468,866),FVector2D(787,868),FVector2D(1098,858),FVector2D(169,1168),FVector2D(467,1173),FVector2D(780,1094),FVector2D(1102,1208)};
    const float PropHeights[]={48,80,100,90,140,140,118,63,72,96,86,72,105,108,100,145};
    auto GroundProp=[&](int Cell,float X,float Y,float H,FLinearColor Tint) {
        const auto* Frame=FindAtlasFrame("prison_props_atlas",Cell);if(!Frame)return;
        const float Scale=H/Frame->Ink.Height(),W=Frame->Ink.Width()*Scale;
        const FVector2D Foot=PropGroundContacts[FMath::Clamp(Cell,0,15)];
        const float AnchorX=X+(Frame->AnchorX-static_cast<float>(Foot.X))*Scale,AnchorY=Y+(Frame->AnchorY-static_cast<float>(Foot.Y))*Scale;
        Atlas(TEXT("prison_props_atlas"),Cell,AnchorX-W*.5f,AnchorY-H,W,H,Tint);
    };
    auto CellDiary=[&](float X,float Y) {
        UTexture2D* Texture=Textures.FindRef(TEXT("prison_props_atlas"));if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
        // These are the actual page edges in the existing open-book painting.
        // Sampling only its pages leaves the original desk corners behind.
        const FVector2D Page[]={FVector2D(1057,101),FVector2D(1087,109),FVector2D(1108,108),FVector2D(1137,120),FVector2D(1118,158),FVector2D(1086,151),FVector2D(1039,143)};
        const FVector2D Centre(1088,130);const float Scale=24.f*WorldZoom/98.f;TArray<FCanvasUVTri> Tris;
        auto Pos=[&](FVector2D P){return FVector2D(OX+(X+(P.X-Centre.X)*Scale)*S,OY+(Y+(P.Y-Centre.Y)*Scale)*S);};
        for(int I=0;I<7;++I) {const FVector2D A=Page[I],B=Page[(I+1)%7];FCanvasUVTri Tri;
            Tri.V0_Pos=Pos(Centre);Tri.V1_Pos=Pos(A);Tri.V2_Pos=Pos(B);
            Tri.V0_UV=Centre/1254.f;Tri.V1_UV=A/1254.f;Tri.V2_UV=B/1254.f;
            Tri.V0_Color=Tri.V1_Color=Tri.V2_Color=FLinearColor(.82f,.78f,.68f,1)*Brightness;Tris.Add(Tri);
        }
        FCanvasTriangleItem Item(Tris,Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;Canvas->DrawItem(Item);++TexturedVisualCount;
    };
    auto DressingProp=[&](const Prop& P,float X,float Y,FLinearColor Tint) {
        int Cell=-1;bool VigilFurniture=false,InfirmaryFurniture=false;
        if(P.Id=="vigil_cot"){Cell=0;InfirmaryFurniture=true;}
        else if(P.Id=="vigil_care_cot"){Cell=0;InfirmaryFurniture=true;}
        else if(P.Id=="vigil_care_chest"){Cell=2;InfirmaryFurniture=true;}
        else if(P.Id=="vigil_washstand"||P.Id=="medical_entry_washstand"){Cell=3;InfirmaryFurniture=true;}
        else if(P.Id=="vigil_barrel")Cell=0;
        else if(P.Id=="vigil_offering"||P.Id=="sanctuary")Cell=1;
        else if(P.Id=="medical_clean_tools"||P.Id=="medical_entry_screen")Cell=3;
        else if(P.Id=="passage_receiving_chest"||P.Id=="armory_bolt_chest"||P.Id=="gallery_north_barrier"||P.Id=="gallery_south_barrier"||P.Id=="cell_mess_chest")Cell=2;
        else if(P.Id=="vigil_pew_x_1"){Cell=0;VigilFurniture=true;}
        else if(P.Id=="vigil_pew_y_1"){Cell=1;VigilFurniture=true;}
        if(Cell<0)return false;
        const FString Atlas=InfirmaryFurniture?TEXT("infirmary_furniture_v1"):VigilFurniture?TEXT("vigil_furniture_atlas"):TEXT("world_dressing_atlas");
        const auto* Rect=FindVisualTextureRect(TCHAR_TO_UTF8(*Atlas),Cell);
        UTexture2D* Texture=Textures.FindRef(FName(*Atlas));
        if(!Rect||!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return false;
        // These stations reuse the original blocked furniture footprints and
        // draw from their measured floor-plane centres, including their feet.
        const float Heights[]={88,48,40,80},InfirmaryHeights[]={PaintedBed(true).Height,PaintedBed(true).Height,82,66};
        const float H=(InfirmaryFurniture?InfirmaryHeights[Cell]:VigilFurniture?90.f:Heights[Cell])*WorldZoom,Scale=H/Rect->Height(),W=Rect->Width()*Scale;
        const auto Foot=InfirmaryFurniture?InfirmaryFurnitureFloorPivots[Cell]:VigilFurniture?VigilFurnitureFloorPivots[Cell]:WorldDressingFloorPivots[Cell];
        if(!InfirmaryFurniture&&!VigilFurniture&&Cell==1)CandleGlow(X,Y-H*.70f,70*WorldZoom,ReducedMotion?1.f:1+.05f*FMath::Sin(Time*7));
        const float Left=X-(Foot.X-Rect->Left)*Scale,Top=Y-(Foot.Y-Rect->Top)*Scale;
        Art(Atlas,Cell,Left,Top,W,H,Tint);++WorldDressingDrawCount;
        WorldDressingDrawBounds.Add(UTF8_TO_TCHAR(P.Id.c_str()),FVector4(Left,Top,Left+W,Top+H));
        return true;
    };
    auto DrawProp=[&](const Prop& P) {
        if((P.Id=="cell_key"||P.Id=="broken_bars"||P.Id.find("riot_corpse_")==0)&&!Flags.Contains(TEXT("riot")))return;
        const FVector2D At=Project(P.X,P.Y);const float X=static_cast<float>(At.X),Y=static_cast<float>(At.Y);if(X< -140||X>1420||Y< -140||Y>860)return;
        int Cell=P.AtlasCell;
        if(P.Id=="armory_gate_mark")Cell=Flags.Contains(TEXT("armory_lever"))?5:4;
        float H=PropHeights[FMath::Clamp(Cell,0,15)];
        if(Cell==1)H=PaintedBed(false).Height*WorldZoom;
        if(P.Id=="cell_journal")H=14*WorldZoom;
        if(Cell==0||Cell==14||P.Id=="sanctuary") {
            const float Flick=ReducedMotion?1.f:1+.06f*FMath::Sin(Time*8+P.X);CandleGlow(X,Y-H*.5f,83*WorldZoom,Flick);
        }
        if(P.Id=="riot_gate"||P.Id=="broken_bars") {
            const float DoorH=94.f*WorldZoom;
            const bool Open=P.Id=="broken_bars"||Flags.Contains(TEXT("cell_open"));
            // The textured leaf shares the exact projected masonry threshold.
            // Opening rotates its ground edge around the real left hinge.
            const float GateX=FMath::FloorToFloat(P.X),GateY=FMath::FloorToFloat(P.Y)+1;
            const FVector2D Hinge=Project(GateX,GateY),Leaf=Open?Project(GateX,GateY-1):Project(GateX+1,GateY),Up(0,-DoorH);
            Quad(TEXT("prison_props_atlas"),Hinge+Up,Leaf+Up,Leaf,Hinge,
                {54.f/1254.f,345.f/1254.f,203.f/1254.f,262.f/1254.f},FLinearColor(.72f,.72f,.70f,1)*Brightness);
        } else if(P.Id=="cell_journal")CellDiary(X,Y);
        else if(Cell==0)Art(TEXT("social_marker_atlas"),8,X-14*WorldZoom,Y-28*WorldZoom,28*WorldZoom,28*WorldZoom,FLinearColor(.84f,.80f,.69f,1)*Brightness,0,true);
        else if(!DressingProp(P,X,Y,FLinearColor(.80f,.77f,.70f,1)*Brightness))GroundProp(Cell,X,Y,H,FLinearColor(.80f,.77f,.70f,1)*Brightness);
        if(P.Id=="cell_key"&&!Flags.Contains(TEXT("cell_key")))Art(TEXT("social_marker_atlas"),9,X-18*WorldZoom,Y-12*WorldZoom,29*WorldZoom,16*WorldZoom,FLinearColor::White,0,true);
        if(P.Id=="armory_lever"&&Flags.Contains(TEXT("armory_lever")))L(X-8*WorldZoom,Y-35*WorldZoom,X+17*WorldZoom,Y-57*WorldZoom,Gold,3*WorldZoom);
    };
    struct FPersonDraw {float X,Y,WX,WY;EnemyKind Kind;CombatMotion Motion;FLinearColor Color;FString Id,State,Sheet;bool Flip=false;int Cell=0;AuthoredSelection Drawn;float Speed=0;};TArray<FPersonDraw> People;
    for(const auto& P:Map.People) {
        const auto Clash=WorldSkirmishState(Map,P);
        const bool RetainedCorpse=Clash.Valid&&Clash.Defeated;
        if((Cleared.Contains(U(P.Id))&&!RetainedCorpse)||!WorldPersonPresent(P,Flags.Contains(TEXT("riot"))))continue;
        const WorldActorMotion A=WorldPersonMotion(Map,P);
        FLinearColor Tint(.62f,.65f,.68f,1);if(P.Variant%3==1)Tint=Tint*FLinearColor(.87f,.80f,.72f,1);if(P.Variant%3==2)Tint=Tint*FLinearColor(.72f,.8f,.88f,1);
        const int Alt=P.Kind==EnemyKind::Prisoner&&!HostilePerson(P)&&P.Variant%3!=0?3:-1;
        const auto Painted=SelectWorldActorSprite(P.Kind,Alt>=0,A);
        const FVector2D At=Project(A.X,A.Y);People.Add({static_cast<float>(At.X),static_cast<float>(At.Y),A.X,A.Y,P.Kind,Painted.Motion,Tint,U(P.Id),U(A.Speed>.001f?"Walk":SocialActionName(A.Social)),U(Painted.Sheet),Painted.Flip,Painted.Cell});
        const CombatAnimationContext Context{Combat.Class,P.Kind,false,false};
        People.Last().Speed=A.Speed;
        const auto Action=A.Speed>.001f?AuthoredWorldAction::Walk:PaintedSocialAction(A.Social);
        const bool Seated=P.Kind==EnemyKind::Guard&&(P.Behaviour==1||P.Behaviour==2);
        const int DrawFacing=Seated?(P.Variant==0?1:3):A.Facing;
        const auto Drawn=PaintedWorldPose(Context,DrawFacing,Action,Time+P.Variant*.7f,false,P.Kind==EnemyKind::Prisoner&&!HostilePerson(P),A.NPCTravelDistance);
        if(Drawn.Pose){People.Last().Drawn=Drawn.Pose;People.Last().Flip=Drawn.Flip;}
        if(Clash.Valid) {
            auto& Person=People.Last();
            Person.State=Clash.Defeated?TEXT("SkirmishDeath"):Clash.Reacting?TEXT("SkirmishHurt"):Clash.Attacking?TEXT("SkirmishAttack"):Clash.Walking?TEXT("SkirmishWalk"):TEXT("SkirmishIdle");
            if(Clash.Attacking||Clash.Reacting||Clash.Defeated) {
                const auto Id=Clash.Defeated?AnimationId::Death:Clash.Reacting?Clash.Reaction:Clash.Attack;
                const float Elapsed=Clash.Defeated||Clash.Reacting?Clash.ReactionElapsed:Clash.AttackElapsed;
                // Complete action keys use the same normal clip clock as the
                // pair's contact events. No rig deformation or added lunge.
                const auto Pose=SampleAuthoredCombat(Id,Context,Elapsed,false,false);
                if(Pose) {
                    Person.Drawn=Pose;Person.Motion=AuthoredWorldMotion(Pose);
                    const bool FaceRight=Clash.Facing==1||Clash.Facing==2;
                    Person.Flip=AuthoredCombatMirrored(*Pose.Bank)!=FaceRight;
                    Person.Sheet=U(Pose.Bank->TextureName);Person.Cell=static_cast<int>(Pose.Index);
                } else Person.State=TEXT("SkirmishMissingAction");
            }
            if(Clash.Reacting&&!Clash.Defeated)Person.Color=Person.Color*FLinearColor(1.f,.82f,.80f,1);
            if(Clash.Defeated)Person.Color=Person.Color*FLinearColor(.75f,.70f,.67f,1);
        }
    }
    for(const auto& E:Map.Encounters)if(E.PersonId.empty()&&!Cleared.Contains(U(E.Id))) {
        for(int I=0;I<static_cast<int>(E.Kinds.size());++I) {
            const EnemyKind Kind=E.Kinds[static_cast<size_t>(I)];const CombatAnimationContext Context{Combat.Class,Kind,false,false};
            const float WX=E.X+I*38/44.f;
            const auto Painted=SelectWorldActorSprite(Kind,false,SampleCombatIdle(Context,Time,I*.7f,ReducedMotion),0,0);
            const FVector2D At=Project(WX,E.Y);People.Add({static_cast<float>(At.X),static_cast<float>(At.Y),WX,E.Y,Kind,Painted.Motion,FLinearColor(.83f,.72f,.68f,1),U(E.Id)+FString::Printf(TEXT("_%d"),I),TEXT("Idle"),U(Painted.Sheet),Painted.Flip,Painted.Cell});
            const auto Drawn=PaintedWorldPose(Context,0,AuthoredWorldAction::Idle,Time);
            if(Drawn.Pose){People.Last().Drawn=Drawn.Pose;People.Last().Flip=Drawn.Flip;}
        }
    }
    const FVector2D PlayerPoint=Project(static_cast<float>(Position.X),static_cast<float>(Position.Y));const float PX=static_cast<float>(PlayerPoint.X),PY=static_cast<float>(PlayerPoint.Y);
    auto DrawPlayer=[&](){
        Oval(PX,PY-4*WorldZoom,19*WorldZoom,6*WorldZoom,FLinearColor(0,0,0,.65f),true);
        const CombatAnimationContext Context{Combat.Class,EnemyKind::Guard,true,false};
        const CombatMotion Motion=SampleWorldDistanceLocomotion(Context,Time,PlayerGait.Distance,Moving?1.f:0.f,Facing,0,ReducedMotion,SelectedClass==0?1.293525f:SelectedClass==1?2.152215f:1.360822f);
        const float H=84*WorldZoom*ClassHeightScale(SelectedClass),WidthScale=1.f;
        const FString Sheet=PlayerAtlasName(SelectedClass);
        auto Drawn=PaintedWorldPose(Context,Facing,Moving?AuthoredWorldAction::Walk:AuthoredWorldAction::Idle,Time,true,false,PlayerGait.Distance,Head);
        if(PlayerTraversalEnabled&&PlayerTraversalPose) {Drawn.Pose=PlayerTraversalPose.Pose;Drawn.Flip=PlayerTraversalPose.Mirrored;}
        const FString GaitName=!Moving?TEXT("Idle"):PlayerTraversalEnabled&&PlayerTraversal.Action==AuthoredWorldAction::Run?TEXT("Run"):TEXT("Walk");
        if(Drawn.Pose&&AuthoredSprite(Drawn.Pose,PX,PY+4*WorldZoom,H,AppearanceColor(),Drawn.Flip))
            AuthoredActorWitness(TEXT("player"),GaitName,Drawn.Pose,Context,PX,PY+4*WorldZoom,H,Drawn.Flip,static_cast<float>(Position.X),static_cast<float>(Position.Y),Moving?PlayerTraversal.SpeedScale:0.f);
        else {
            RigAtlas(Sheet,Motion.Cell,PX,PY+4*WorldZoom,H,WidthScale,Motion.Rig,AppearanceColor());
            ActorWitness(TEXT("player"),Moving?TEXT("Walk"):TEXT("Idle"),Sheet,Motion,Context,PX,PY+4*WorldZoom,H,WidthScale,false,static_cast<float>(Position.X),static_cast<float>(Position.Y));
        }
    };
    auto DrawPerson=[&](const FPersonDraw& P) {
        const float H=(P.Kind==EnemyKind::Boss?175:76)*WorldZoom,Y=P.Y+4*WorldZoom;
        Oval(P.X,P.Y-4*WorldZoom,18*WorldZoom,6*WorldZoom,FLinearColor(0,0,0,.65f),true);
        const CombatAnimationContext Context{Combat.Class,P.Kind,false,false};
        const bool Drawn=P.Drawn&&AuthoredSprite(P.Drawn,P.X,Y,H,P.Color*Brightness,P.Flip);
        if(Drawn)AuthoredActorWitness(P.Id,P.State,P.Drawn,Context,P.X,Y,H,P.Flip,P.WX,P.WY,P.Speed);
        else {RigAtlas(P.Sheet,P.Cell,P.X,Y,H,1,P.Motion.Rig,P.Color*Brightness,P.Flip);ActorWitness(P.Id,P.State,P.Sheet,P.Motion,Context,P.X,Y,H,1,P.Flip,P.WX,P.WY);}
        if(!Drawn&&P.Kind==EnemyKind::Guard&&(P.State==TEXT("deal_cards")||P.State==TEXT("drink"))) {
            const CombatVertex Hand=SampleSocialHand(Context,P.Motion.Rig,true,P.Flip);Art(TEXT("social_marker_atlas"),P.State==TEXT("deal_cards")?0:1,P.X+Hand.X*H-8,Y-Hand.Y*H-12,16,18,FLinearColor::White,0,true);
        }
    };
    // Walls, furniture and characters share one ground-foot depth ordering.
    // A player walking behind a desk is genuinely occluded by its painted top.
    struct FWorldDrawEntry {float Depth;int Type,Index;};TArray<FWorldDrawEntry> Entries;
    for(int I=0;I<Walls.Num();++I)Entries.Add({WorldGroundDepth(Walls[I].X+.5f,Walls[I].Y+.5f),0,I});
    for(int I=0;I<static_cast<int>(Map.Props.size());++I) {const auto& Prop=Map.Props[static_cast<size_t>(I)];Entries.Add({WorldGroundDepth(Prop.X,Prop.Y),1,I});}
    for(int I=0;I<People.Num();++I)Entries.Add({WorldGroundDepth(People[I].WX,People[I].WY),2,I});
    for(int I=0;I<static_cast<int>(Map.People.size());++I) {const auto& P=Map.People[static_cast<size_t>(I)];
        if(P.Kind==EnemyKind::Guard&&(P.Behaviour==1||P.Behaviour==2))Entries.Add({WorldGroundDepth(P.X,P.Y)-.04f,4,I});}
    Entries.Add({WorldGroundDepth(static_cast<float>(Position.X),static_cast<float>(Position.Y)),3,0});
    Entries.Sort([](const FWorldDrawEntry& A,const FWorldDrawEntry& B){return A.Depth!=B.Depth?A.Depth<B.Depth:A.Type!=B.Type?A.Type<B.Type:A.Index<B.Index;});
    for(const auto& Entry:Entries) {
        if(Entry.Type==0)DrawWall(Walls[Entry.Index]);else if(Entry.Type==1)DrawProp(Map.Props[static_cast<size_t>(Entry.Index)]);
        else if(Entry.Type==2)DrawPerson(People[Entry.Index]);
        else if(Entry.Type==4){const auto& P=Map.People[static_cast<size_t>(Entry.Index)];const auto At=Project(P.X,P.Y);GuardChair(static_cast<float>(At.X),static_cast<float>(At.Y)+4*WorldZoom,76*WorldZoom,FLinearColor(.80f,.77f,.70f,1)*Brightness,P.Variant!=0);}
        else DrawPlayer();
    }
    for(const auto& E:Map.Encounters)if(E.PersonId.empty()&&!Cleared.Contains(U(E.Id))) {
        const FVector2D At=Project(E.X,E.Y);const float X=static_cast<float>(At.X),Y=static_cast<float>(At.Y);
        if(X>10&&X<1270&&Y>100&&Y<600) {Art(TEXT("social_marker_atlas"),6,X-11,Y-(Area==5?160:80)*WorldZoom,22,24,FLinearColor::White,0,true);if(FVector2D::Distance(Position,FVector2D(E.X,E.Y))<3.6f)Center(U(E.Title),X,Y+10,14,Ivory);}
    }
    if(LabelProp&&!Cinematic) {
        const auto& P=*LabelProp;
        const FString Hint=P.Id=="cell_key"?TEXT("Take cell key"):P.Id=="riot_gate"?Flags.Contains(TEXT("cell_open"))?TEXT("Cell door"):Flags.Contains(TEXT("cell_key"))?TEXT("Unlock cell"):TEXT("Investigate gate"):U(P.Name);
        // Keep interaction text above the scene rather than over a small cell's
        // character. Its real input/distance/line-of-sight selection is unchanged.
        Panel(230,166,580,32);Center(TEXT("E  ")+Hint,520,173,15,Gold);
    }
    for(int I=0;I<24;++I) {float X=FMath::Fmod(I*137.f+Time*4,1280.f),Y=FMath::Fmod(I*81.f-Time*3+7200,720.f);Disc(X,Y,.7f,FLinearColor(.35f,.24f,.10f,.08f),true);}
    Panel(8,8,1264,69,true);
    const FString DisplayRoomName=Area==2?TEXT("Infirmary & Chapel"):U(Map.Name);
    T(DisplayRoomName.ToUpper(),27,15,25,Ivory);T(U(Map.Subtitle),29,48,14,Muted);
    T(Objective(),530,22,18,Gold);T(TEXT("CHAPTER I  /  BLACKTHORN GAOL"),530,49,13,Muted);
    if(!Cinematic) {
        const float PlayerX=static_cast<float>(Position.X),PlayerY=static_cast<float>(Position.Y);
        const bool Riot=Flags.Contains(TEXT("riot")),CellOpen=Flags.Contains(TEXT("cell_open"));
        // The lens clips real texture artwork with UV interpolation. Its
        // surroundings stay transparent rather than obscuring the game world.
        auto MapRect=[&](const FString& Name,float X,float Y,float W,float H,AtlasUV UV,FLinearColor Ink) {
            UTexture2D* Texture=Textures.FindRef(FName(*Name));
            if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid())return;
            const auto Polygon=ClipLocalMapRect(X,Y,W,H,UV.U,UV.V,UV.Width,UV.Height);
            if(Polygon.size()<3)return;
            TArray<FCanvasUVTri> Tris;
            auto Pixel=[&](const LocalMapVertex& P){return FVector2D(OX+(LocalMapCentreX+P.X)*S,OY+(LocalMapCentreY+P.Y)*S);};
            for(size_t I=1;I+1<Polygon.size();++I) {
                const auto& A=Polygon[0];const auto& B=Polygon[I];const auto& C=Polygon[I+1];FCanvasUVTri Tri;
                Tri.V0_Pos=Pixel(A);Tri.V1_Pos=Pixel(B);Tri.V2_Pos=Pixel(C);
                Tri.V0_UV=FVector2D(A.U,A.V);Tri.V1_UV=FVector2D(B.U,B.V);Tri.V2_UV=FVector2D(C.U,C.V);
                Tri.V0_Color=Tri.V1_Color=Tri.V2_Color=Ink;Tris.Add(Tri);
            }
            FCanvasTriangleItem Item(Tris,Texture->GetResource());Item.BlendMode=SE_BLEND_Translucent;Canvas->DrawItem(Item);++TexturedVisualCount;
        };
        auto MapIcon=[&](int Cell,float WX,float WY,float Size,FLinearColor Ink) {
            const auto* Rect=FindVisualTextureRect("social_marker_atlas",Cell);if(!Rect)return;
            const auto At=LocalMapPosition(WX,WY,PlayerX,PlayerY);
            const float Scale=Size/FMath::Max(Rect->Width(),Rect->Height()),W=Rect->Width()*Scale,H=Rect->Height()*Scale;
            MapRect(TEXT("social_marker_atlas"),At.X-W*.5f,At.Y-H*.5f,W,H,
                {Rect->Left/1254.f,Rect->Top/1254.f,Rect->Width()/1254.f,Rect->Height()/1254.f},Ink);
        };
        const float MS=LocalMapPixelsPerTile;
        MapRect(TEXT("ui_chrome_atlas"),-LocalMapRadius,-LocalMapRadius,LocalMapRadius*2,LocalMapRadius*2,
            {90.f/1254.f,110.f/1254.f,155.f/1254.f,150.f/1254.f},FLinearColor(.15f,.17f,.19f,1));
        const int MinX=FMath::FloorToInt(PlayerX-LocalMapWorldRadius),MaxX=FMath::CeilToInt(PlayerX+LocalMapWorldRadius);
        const int MinY=FMath::FloorToInt(PlayerY-LocalMapWorldRadius),MaxY=FMath::CeilToInt(PlayerY+LocalMapWorldRadius);
        for(int Y=MinY;Y<=MaxY;++Y)for(int X=MinX;X<=MaxX;++X) {
            Tile V=TileAt(Map,X,Y);if(Area==0&&!Riot&&IsOpeningCellDoorway(X,Y))V=Tile::Bars;
            if(!TileIsBuilt(V))continue;
            const auto At=LocalMapPosition(static_cast<float>(X),static_cast<float>(Y),PlayerX,PlayerY);
            if(V==Tile::Wall) {
                const auto UV=WorldWallTopUV();
                MapRect(TEXT("prison_tiles_atlas"),At.X,At.Y,MS,MS,{UV.U,UV.V,UV.Width,UV.Height},FLinearColor(.16f,.22f,.27f,1));
            } else if(V==Tile::Wood) {
                MapRect(TEXT("prison_tiles_atlas"),At.X,At.Y,MS,MS,{(314.f+(X%4)*78.f)/1254.f,(628.f+(Y%4)*78.f)/1254.f,78.f/1254.f,78.f/1254.f},FLinearColor(.69f,.61f,.48f,1));
            } else if(V==Tile::Bars) {
                MapRect(TEXT("iron_bar_panel"),At.X,At.Y,MS,MS,{249.f/1254.f,111.f/1254.f,753.f/1254.f,1035.f/1254.f},FLinearColor(.88f,.78f,.55f,1));
            } else if(HasMapArt) {
                const auto UV=MapFloorMaterialUV(Area,X,Y);
                MapRect(MapArt,At.X,At.Y,MS,MS,{UV.U,UV.V,UV.Width,UV.Height},FLinearColor(.74f,.74f,.74f,1));
            } else MapRect(TEXT("prison_tiles_atlas"),At.X,At.Y,MS,MS,{0,0,.25f,.25f},FLinearColor(.65f,.65f,.65f,1));
            if(TileSupportsWalking(V))for(const auto& Dressing:WorldGroundDressing) {
                AtlasUV UV;if(WorldGroundTileUV(Map,Dressing,Area,X,Y,Riot,UV))
                    MapRect(UTF8_TO_TCHAR(WorldGroundDressingTexture(Dressing)),At.X,At.Y,MS,MS,UV,FLinearColor(.8f,.8f,.8f,Dressing.Opacity));
            }
        }
        auto Visible=[&](float X,float Y){return LocalMapActorVisible(Map,Area,Riot,CellOpen,PlayerX,PlayerY,X,Y);};
        for(const auto& P:Map.Props) {
            const FString Id=U(P.Id);
            if((Id==TEXT("cell_key")||Id==TEXT("broken_bars")||Id.StartsWith(TEXT("riot_corpse_")))&&!Riot)continue;
            const bool Done=Flags.Contains(Id)||(Id==TEXT("corpse_weapon")&&Flags.Contains(TEXT("weapon")));
            if(Id==TEXT("riot_gate")) {if(!CellOpen)MapIcon(13,P.X,P.Y,15,FLinearColor(1.f,.87f,.48f,1));continue;}
            if(Done)continue;
            if(Id==TEXT("sanctuary"))MapIcon(8,P.X,P.Y,13,FLinearColor::White);
            else if(Id==TEXT("boss_exit"))MapIcon(4,P.X,P.Y,15,FLinearColor(.7f,1.f,.77f,1));
            else if(Id==TEXT("cell_key")||Id==TEXT("service_key")||Id==TEXT("gallery_key"))MapIcon(9,P.X,P.Y,12,FLinearColor(1.f,.95f,.6f,1));
            else if(Id==TEXT("corpse_weapon")||Id==TEXT("armory_chest")||Id==TEXT("armory_lever"))MapIcon(5,P.X,P.Y,11,FLinearColor(1.f,.9f,.65f,1));
        }
        for(const auto& P:Map.People) {
            if(!WorldPersonCanEngage(Map,P))continue;
            // Locked prisoners cannot gain a roaming marker from an ambient
            // patrol offset beyond their initial closed cell.
            if(Area==0&&!Riot&&P.Kind==EnemyKind::Prisoner&&!Visible(P.X,P.Y))continue;
            const auto A=WorldPersonMotion(Map,P);if(!Visible(A.X,A.Y))continue;
            MapIcon(HostilePerson(P)?6:7,A.X,A.Y,HostilePerson(P)?13.f:10.f,
                HostilePerson(P)?FLinearColor(1.f,.48f,.38f,1):FLinearColor(.48f,.9f,.85f,1));
        }
        for(const auto& E:Map.Encounters)if(E.PersonId.empty()&&!Cleared.Contains(U(E.Id))&&Visible(E.X,E.Y))
            MapIcon(6,E.X,E.Y,14,FLinearColor(1.f,.48f,.38f,1));
        // Mark the real traversal thresholds, not arbitrary district edges.
        if(Area>0)MapIcon(4,3.2f,18.5f,15,FLinearColor(.65f,1.f,.78f,1));
        MapIcon(DoorReason().IsEmpty()?4:13,50.8f,18.5f,15,FLinearColor(.85f,1.f,.65f,1));
        // The narrow rim samples the existing painted brass divider.
        for(int I=0;I<LocalMapClipSides;++I) {
            const float A=I*2*PI/LocalMapClipSides,B=(I+1)*2*PI/LocalMapClipSides;
            auto Rim=[&](float Angle,float Radius){return FVector2D(LocalMapCentreX+FMath::Cos(Angle)*Radius,LocalMapCentreY+FMath::Sin(Angle)*Radius);};
            Quad(TEXT("ui_chrome_atlas"),Rim(A,89),Rim(B,89),Rim(B,82),Rim(A,82),
                {90.f/1254.f,465.f/1254.f,151.f/1254.f,17.f/1254.f},FLinearColor(.95f,.88f,.66f,1));
        }
        Art(TEXT("ui_chrome_atlas"),15,LocalMapCentreX-12,LocalMapCentreY-11,24,22,
            FLinearColor(1.5f,1.5f,.15f,1),LocalMapFacingDegrees(Facing),true);
        Center(TEXT("N"),LocalMapCentreX,98,13,Gold*1.4f);
        Center(DisplayRoomName,LocalMapCentreX,287,15,Ivory);
    }
    Panel(8,646,1264,66,true);
    T(CharacterName+TEXT("  -  ")+U(ClassName(Combat.Class))+FString::Printf(TEXT("  Lv %d"),Combat.Player.Level),26,657,17,Ivory);
    Bar(TEXT("Health"),static_cast<float>(Combat.Player.Health),static_cast<float>(Combat.Player.MaxHealth),370,654,200,Crimson*1.1f);
    Bar(U(ResourceName(Combat.Class)),static_cast<float>(Combat.Player.Resource),static_cast<float>(Combat.Player.MaxResource),600,654,200,ClassColor());
    T(FString::Printf(TEXT("XP %d   Next %d"),Combat.Player.XP,Combat.XPToNextLevel()),27,688,14,Gold);
    T(TEXT("E talk / search   F fight   I inventory   J journal   Esc pause"),839,677,13,Muted);
    if(Screen==EDemoScreen::Explore&&!Cinematic&&(Area!=0||Flags.Contains(TEXT("cell_open")))) {
        const Malediction::Encounter* Nearby=nullptr;float BestDistance=2.6f;
        for(const auto& E:Map.Encounters) {
            float EX=E.X,EY=E.Y;bool Eligible=true;
            if(!E.PersonId.empty())for(const Person& P:Map.People)if(P.Id==E.PersonId){Eligible=WorldPersonCanEngage(Map,P);const WorldActorMotion A=WorldPersonMotion(Map,P);EX=A.X;EY=A.Y;break;}
            if(!Eligible)continue;
            const float Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(EX,EY)));
            if(!Cleared.Contains(U(E.Id))&&Distance<BestDistance
                &&HasInteractionLine(Map,static_cast<float>(Position.X),static_cast<float>(Position.Y),EX,EY,Flags.Contains(TEXT("cell_open")))) {Nearby=&E;BestDistance=Distance;}
        }
        if(Nearby) {
            FString Name=U(Nearby->Title);
            if(!Nearby->PersonId.empty())for(const auto& P:Map.People)if(P.Id==Nearby->PersonId) {Name=U(P.Name);break;}
            if(Name.Len()>28)Name=Name.Left(26)+TEXT("...");
            const float FightY=DialogueTime>0&&Subtitles?447.f:590.f;
            Button(TEXT("fight_nearby"),TEXT("F  Fight ")+Name,853,FightY,397,43);
        }
    }

}
void AMaledictionHUD::DrawCombat()
{
    CombatDescription.Empty();
    CombatRenderWitness=FCombatRenderWitness();
    const AnimationEvent* Event=AnimationIndex>=0&&AnimationIndex<static_cast<int>(Combat.LastAnimations.size())?&Combat.LastAnimations[static_cast<size_t>(AnimationIndex)]:nullptr;
    const bool Ready=AnimationIndex<0&&!Combat.BattleOver();
    bool BossArena=false;for(const auto& Enemy:Combat.Enemies)BossArena|=Enemy.Kind==EnemyKind::Boss;
    const TCHAR* Stages[]={TEXT("combat_cellblock"),TEXT("combat_cold_passage"),TEXT("combat_vigil_room"),TEXT("combat_armory"),TEXT("combat_riot_gallery"),TEXT("combat_medical_chamber")};
    Picture(Combat.BossSecondPhase()?TEXT("combat_lower_ward"):Stages[FMath::Clamp(Area,0,5)],0,0,1280,720,FLinearColor(.78f,.78f,.78f,1)*Brightness);
    const auto TurnBox=CombatHudLayout::Turn;Panel(TurnBox.X,TurnBox.Y,TurnBox.W,TurnBox.H);
    auto Meter=[&](float Value,float Maximum,float X,float Y,float Width,int Fill,bool NumberInside) {
        const float Fraction=Maximum>0?FMath::Clamp(Value/Maximum,0.f,1.f):0;
        const float MeterHeight=NumberInside?CombatHudLayout::EnemyHealthHeight:16.f;
        Nine(TEXT("ui_chrome_atlas"),5,X,Y,Width,MeterHeight,4,FLinearColor(.66f,.66f,.66f,1));
        const auto* FillRect=FindVisualTextureRect("ui_chrome_atlas",Fill);UTexture2D* BarTexture=Textures.FindRef(FName(TEXT("ui_chrome_atlas")));
        if(FillRect&&BarTexture&&Fraction>0)PictureRegion(TEXT("ui_chrome_atlas"),X+4,Y+4,(Width-8)*Fraction,MeterHeight-8,
            FillRect->Left/static_cast<float>(BarTexture->GetSizeX()),FillRect->Top/static_cast<float>(BarTexture->GetSizeY()),
            FillRect->Width()*Fraction/BarTexture->GetSizeX(),FillRect->Height()/static_cast<float>(BarTexture->GetSizeY()),FLinearColor(.8f,.8f,.8f,1));
        if(NumberInside) {
            CombatForecastDrawWitness.CaptureText=4;
            Center(FString::Printf(TEXT("%d / %d"),FMath::Max(0,FMath::RoundToInt(Value)),FMath::RoundToInt(Maximum)),X+Width*.5f,Y+CombatHudLayout::EnemyHealthTextInset,CombatHudLayout::EnemyHealthTextSize,Ivory);
            CombatForecastDrawWitness.CaptureText=0;
        }
    };
    const bool PlayerTurn=!Event||Event->Actor<0;
    T(Ready?TEXT("Your turn"):Combat.BattleOver()?TEXT("Battle ended"):PlayerTurn?TEXT("Your action"):TEXT("Enemy turn"),30,24,22,Ivory);
    T(FString::Printf(TEXT("Round %d"),FMath::Max(1,Combat.Round)),258,31,15,Gold);
    T(Area==2?TEXT("Infirmary & Chapel"):U(WorldRooms()[static_cast<size_t>(Area)].Name),30,50,12,Muted);
    const float P=Event?FMath::Clamp(AnimationTime/AnimationDuration(*Event),0.f,1.f):0;
    if(Event&&Event->Check.Rolled) {
        const auto Dice=CombatHudLayout::Dice;Panel(Dice.X,Dice.Y,Dice.W,Dice.H);
        CombatForecastDrawWitness.CaptureText=4;
        T(Event->Check.Critical?TEXT("CRITICAL"):Event->Check.Hit?TEXT("HIT"):TEXT("MISS"),438,24,26,Event->Check.Hit?Gold:Muted);
        T(FString::Printf(TEXT("d20 %d / DC %d"),Event->Check.Roll,Event->Check.DC),628,32,16,Ivory);
        CombatForecastDrawWitness.CaptureText=0;
    }
    if(Event&&Event->ReactionToken&&Combat.AwaitingReaction()&&Combat.PendingProjectile().Token==Event->ReactionToken) {
        const auto Clip=GetCombatClip(Event->Type,CombatAnimationContext{Combat.Class,Combat.Enemies[static_cast<size_t>(Event->Actor)].Kind,false,false},ReducedMotion);
        const float Flight=(AnimationTime/Clip.Duration-Clip.Release)/(Clip.Impact-Clip.Release);
        const bool Window=Flight>=Combat.PendingProjectile().WindowOpen&&Flight<=Combat.PendingProjectile().WindowClose;
        const auto Reaction=CombatHudLayout::Reaction;Panel(Reaction.X,Reaction.Y,Reaction.W,Reaction.H,true);
        const bool Pressed=ReactionInputToken==Event->ReactionToken;
        Center(Pressed?(ReactionFirstPress>=Combat.PendingProjectile().WindowOpen&&ReactionFirstPress<=Combat.PendingProjectile().WindowClose?TEXT("DODGE TIMED"):TEXT("TOO EARLY / TOO LATE")):Window?TEXT("DODGE NOW"):TEXT("WATCH THE PROJECTILE"),640,410,23,Window?FLinearColor(1,.84f,.19f,1):Gold);
        Button(TEXT("dodge"),TEXT("Space / A / Click  Dodge"),476,443,328,28,!Pressed);
    }
    const CombatStageLayout Stage=MakeCombatStageLayout(BossArena);
    const CombatAnimationContext PlayerContext{Combat.Class,EnemyKind::Guard,true,false};
    const CombatStageActor PlayerBase=MakeCombatActor(Stage,PlayerContext);
    TArray<CombatStageActor> EnemyBases;
    for(int I=0;I<static_cast<int>(Combat.Enemies.size());++I)
        EnemyBases.Add(MakeCombatActor(Stage,{Combat.Class,Combat.Enemies[static_cast<size_t>(I)].Kind,false,false},I,static_cast<int>(Combat.Enemies.size())));
    auto BaseAt=[&](int Index)->CombatStageActor {return Index<0||!EnemyBases.IsValidIndex(Index)?PlayerBase:EnemyBases[Index];};
    const int PresentedActor=Event?AnimationPresentedActor(*Event):-1;
    const auto DodgeNow=DodgeTimeline.Sample(Time);
    const auto ConcurrentPose=DodgeNow.Active&&DodgeBank?SelectAuthoredFrame(*DodgeBank,DodgeNow.Progress):AuthoredSelection{};
    const auto Incoming=Event&&Event->ReactionToken?IncomingProjectileFlight(*Event):DodgeProjectileFlight{};
    bool SuccessfulReaction=false;
    if(Event&&Event->ReactionToken)for(const auto& Outcome:Combat.LastAnimations)
        if(Outcome.Type==AnimationId::Dodge&&Outcome.ReactionToken==Event->ReactionToken)SuccessfulReaction=true;
    CombatRenderWitness.DodgeUnavailable=DodgeUnavailable;CombatRenderWitness.DodgeReplaysSkipped=DodgeReplaysSkipped;
    CombatAnimationContext EventContext=Event?BaseAt(PresentedActor).Context:PlayerContext;
    EventContext.Ranged=Event&&EventContext.Player&&IsAttackAnimation(Event->Type)&&Event->Action==ActionId::RangedAttack;
    CombatStageContact Contact;Contact.ActorContactFoot=PlayerBase.Foot;Contact.TargetHit={PlayerBase.Foot.X,Stage.FloorY-PlayerBase.Height*.54f};Contact.Ground={PlayerBase.Foot.X,Stage.FloorY};
    CombatMotion ActiveMotion=SampleCombatIdle(PlayerContext,Time,0,ReducedMotion);
    AuthoredSelection ActiveAuthored;
    if(Event) {
        CombatStageActor Actor=BaseAt(PresentedActor);Actor.Context=EventContext;
        const auto TargetActor=BaseAt(Event->Target);
        const auto Clip=GetCombatClip(Event->Type,EventContext,ReducedMotion);
        ActiveAuthored=SampleAuthoredCombat(Event->Type,EventContext,AnimationTime,EventContext.Player&&Combat.Unarmed&&!EventContext.Ranged,ReducedMotion,EventContext.Player?Head:0);
        if(ActiveAuthored) {
            UTexture2D* AuthoredTexture=Textures.FindRef(FName(UTF8_TO_TCHAR(ActiveAuthored.Bank->TextureName)));
            if(!AuthoredTexture||!AuthoredTexture->GetResource()||!AuthoredTexture->GetResource()->TextureRHI.IsValid()
                ||AuthoredTexture->GetSizeX()!=ActiveAuthored.Bank->TextureWidth||AuthoredTexture->GetSizeY()!=ActiveAuthored.Bank->TextureHeight)ActiveAuthored={};
        }
        if(ActiveAuthored) {
            ActiveMotion=SampleAuthoredMotion(ActiveAuthored,Event->Type,EventContext,AnimationTime,ReducedMotion);
            const auto AuthoredImpact=SelectAuthoredFrame(*ActiveAuthored.Bank,Clip.Impact);
            const auto ImpactMotion=SampleAuthoredMotion(AuthoredImpact,Event->Type,EventContext,Clip.Duration*Clip.Impact,ReducedMotion);
            Contact=ResolveAuthoredStageContact(Stage,Actor,TargetActor,Event->Type,*AuthoredImpact.Frame,ImpactMotion,AuthoredCombatMirrored(*ActiveAuthored.Bank));
        } else {
            ActiveMotion=SampleStageMotion(Stage,Event->Type,EventContext,AnimationTime,TargetActor.Height,ReducedMotion,Head);
            const auto Impact=SampleStageMotion(Stage,Event->Type,EventContext,Clip.Duration*Clip.Impact,TargetActor.Height,ReducedMotion,Head);
            Contact=ResolveStageContact(Stage,Actor,TargetActor,Event->Type,Impact,FindCombatPaintedAnchor(Event->Type,EventContext,Head));
        }
    }
    // A queued Death keeps the living pose until that actual event. Once its
    // event has finished, the complete final painted frame persists across
    // later actors and turns, rather than returning to an idle body.
    auto DeathHasSettled=[&](int Index,float Health) {
        return AnimationDeathHasSettled(Combat.LastAnimations,AnimationIndex,Index,Health);
    };
    auto RestSelection=[&](const CombatAnimationContext& Context,bool Dead,bool& Flip) {
        Flip=false;const bool Unarmed=Context.Player&&Combat.Unarmed;
        if(Dead) {
            const auto* Bank=FindAuthoredBank(AnimationId::Death,Context,Unarmed,Context.Player?Head:0);
            if(Bank)Flip=AuthoredCombatMirrored(*Bank);
            return Bank?SelectAuthoredFrame(*Bank,1.f):AuthoredSelection{};
        }
        const AuthoredDirection Direction=Context.Player?AuthoredDirection::East:AuthoredDirection::West;
        const auto Rest=SampleAuthoredLocomotion(Context,Direction,false,Time,-1,Unarmed,false,Context.Player?Head:0);
        Flip=Rest.Mirrored;
        return Rest.Pose;
    };
    bool PlayerRestFlip=false;
    const bool PlayerDead=DeathHasSettled(-1,DisplayHP);
    const auto PlayerRest=RestSelection(PlayerContext,PlayerDead,PlayerRestFlip);
    CombatStageFrame PlayerFrame{PlayerBase,PlayerRest?AuthoredWorldMotion(PlayerRest):SampleCombatIdle(PlayerContext,Time,0,ReducedMotion)};
    if(PlayerDead&&!PlayerRest){PlayerFrame.Motion.Cell=15;PlayerFrame.Motion.Rig=CombatRig();}
    // Missing action art is exposed by the diagnostic witness. It must never
    // turn the attached body into a procedurally bent imitation of a dodge.
    if(Event&&Event->Type==AnimationId::Dodge&&!ActiveAuthored)ActiveMotion=PlayerFrame.Motion;
    FLinearColor PTint=FLinearColor::White;
    if(Event&&PresentedActor<0) {
        if(ActiveAuthored||(Event->Type!=AnimationId::Hurt&&Event->Type!=AnimationId::Bleed))PlayerFrame.Motion=ActiveMotion;
        PlayerFrame=PoseStageActor(PlayerBase,PlayerFrame.Motion,Contact);
    }
    if(ConcurrentPose)PlayerFrame.Motion=AuthoredWorldMotion(ConcurrentPose);
    if(Event&&Event->Target<0&&Event->Actor>=0&&IsAttackAnimation(Event->Type)&&ActiveMotion.TargetRecoil>0&&!SuccessfulReaction) {
        PlayerFrame.Motion.Cell=11;PlayerFrame.Motion.Rig.Lean=ActiveMotion.TargetRecoil*8.f;PlayerFrame.Motion.Rig.HeadTilt=ActiveMotion.TargetRecoil*12.f;
        PlayerFrame.Actor.Foot.X-=ActiveMotion.TargetRecoil*21.f*PlayerBase.GeometryScale;PTint=FLinearColor(1,.9f,.88f,1);
    }
    TArray<CombatStageFrame> EnemyFrames;
    TArray<FLinearColor> EnemyTints;
    TArray<AuthoredSelection> EnemyRestSelections;
    TArray<bool> EnemyRestFlips;
    for(int I=0;I<EnemyBases.Num();++I) {
        const Fighter& E=Combat.Enemies[static_cast<size_t>(I)];
        FLinearColor Tint=FLinearColor::White;
        const float HP=EnemyDisplayHP.IsValidIndex(I)?EnemyDisplayHP[I]:static_cast<float>(E.Health);
        const bool DeathPresented=DeathHasSettled(I,HP);bool RestFlip=false;
        const auto Rest=RestSelection(EnemyBases[I].Context,DeathPresented,RestFlip);
        CombatStageFrame Frame{EnemyBases[I],Rest?AuthoredWorldMotion(Rest):SampleCombatIdle(EnemyBases[I].Context,Time,I*.7f+1,ReducedMotion)};
        if(DeathPresented) {if(!Rest){Frame.Motion.Cell=3;Frame.Motion.Rig=CombatRig();}Tint.A=.65f;}
        if(Event&&PresentedActor==I) {
            if(ActiveAuthored||(Event->Type!=AnimationId::Hurt&&Event->Type!=AnimationId::Bleed))Frame.Motion=ActiveMotion;
            Frame=PoseStageActor(EnemyBases[I],Frame.Motion,Contact);
            if(Event->Type==AnimationId::Death)Tint.A=1-P*.35f;
        }
        if(Event&&Event->Target==I&&Event->Actor<0&&IsAttackAnimation(Event->Type)&&ActiveMotion.TargetRecoil>0) {
            Frame.Motion.Cell=2;Frame.Motion.Rig.Lean=-ActiveMotion.TargetRecoil*8.f;Frame.Motion.Rig.HeadTilt=-ActiveMotion.TargetRecoil*12.f;
            Frame.Actor.Foot.X+=ActiveMotion.TargetRecoil*21.f*Frame.Actor.GeometryScale;Tint=FLinearColor(1,.9f,.88f,1);
        }
        EnemyFrames.Add(Frame);EnemyTints.Add(Tint);EnemyRestSelections.Add(Rest);EnemyRestFlips.Add(RestFlip);
    }
    CombatHeldPose HeldPose;CombatHeldItem HeldItem;
    if(Event&&PresentedActor<0&&!ActiveAuthored)HeldPose=SampleCombatHeldPose(Event->Type,EventContext,AnimationTime,ReducedMotion,Head);
    else if(!Event&&!PlayerRest&&Flags.Contains(TEXT("ranged"))&&!Combat.Unarmed) {
        const auto Id=SelectedClass==0?AnimationId::DaggerSlash:SelectedClass==1?AnimationId::AxeChop:AnimationId::StaffStrike;
        HeldPose=SampleCombatHeldPose(Id,PlayerContext,.001f,ReducedMotion,Head);
    }
    if(HeldPose.Active) {
        if(HeldPose.Kind==CombatHeldPropKind::HealingBottle&&Event&&Event->Action==ActionId::ResourceTonic)HeldPose.Kind=CombatHeldPropKind::ResourceBottle;
        PlayerFrame=PoseStageActor(PlayerBase,HeldPose.Motion,Contact);
        HeldItem=ResolveCombatHeldItem(PlayerFrame,HeldPose,Event&&Event->Action==ActionId::ResourceTonic);
        CombatRenderWitness.HeldPose=true;CombatRenderWitness.HeldKind=static_cast<int>(HeldPose.Kind);CombatRenderWitness.HeldCell=HeldItem.Cell;
        CombatRenderWitness.HeldBodyAtlas=UTF8_TO_TCHAR(HeldPose.BodyAtlas);
        CombatRenderWitness.HeldGripX=HeldItem.Grip.X;CombatRenderWitness.HeldGripY=HeldItem.Grip.Y;
        const auto Tip=HeldItem.Atlas?SampleCombatHeldItemVertex(HeldItem,HeldItem.SourceTip.X,HeldItem.SourceTip.Y):HeldItem.Support;
        CombatRenderWitness.HeldTipX=Tip.X;CombatRenderWitness.HeldTipY=Tip.Y;
        CombatRenderWitness.HeldSupportX=HeldItem.Support.X;CombatRenderWitness.HeldSupportY=HeldItem.Support.Y;
        const auto Hand=StagePaintPoint(PlayerFrame,HeldPose.Grip);CombatRenderWitness.HeldHandX=Hand.X;CombatRenderWitness.HeldHandY=Hand.Y;
        CombatRenderWitness.HeldMouthX=HeldItem.Mouth.X;CombatRenderWitness.HeldMouthY=HeldItem.Mouth.Y;
        CombatRenderWitness.HeldRaise=HeldPose.Raise;CombatRenderWitness.HeldDraw=HeldPose.Draw;
        const auto ItemLaunch=CombatHeldLaunch(PlayerFrame,HeldPose,HeldItem);
        CombatRenderWitness.HeldLaunchX=ItemLaunch.X;CombatRenderWitness.HeldLaunchY=ItemLaunch.Y;
        CombatRenderWitness.HeldSupportHandX=HeldItem.HandSupport.X;CombatRenderWitness.HeldSupportHandY=HeldItem.HandSupport.Y;
    }
    DrawCombatBlood(true);
    // Idle/dead actors share this draw routine, but must not replace the
    // active event's same-draw geometry witness with their own measurements.
    auto DrawAuthoredActor=[&](const AuthoredSelection& Selection,const CombatStageFrame& Frame,FLinearColor Tint,bool Flip,bool Active,int Index,bool Dead) {
        if(!Selection)return false;
        const FCombatRenderWitness SavedWitness=CombatRenderWitness;
        const FCombatRenderWitness SavedAuthored=LastAuthoredDrawWitness;
        const uint64 SavedFrame=LastAuthoredDrawFrame;const int SavedTriangles=LastAuthoredDrawTriangles;
        const bool Drawn=AuthoredSprite(Selection,Frame.Actor.Foot.X,Frame.Actor.Foot.Y,Frame.Actor.Height,Tint,Flip);
        if(Drawn)AuthoredActorWitness(Index<0?TEXT("combat_player"):FString::Printf(TEXT("combat_enemy_%d"),Index),
            Index<0&&ConcurrentPose?TEXT("dodge"):Active?U(AnimationName(Event->Type)):Dead?TEXT("Downed"):TEXT("Idle"),Selection,Frame.Actor.Context,
            Frame.Actor.Foot.X,Frame.Actor.Foot.Y,Frame.Actor.Height,Flip,0,0,0);
        if(Index<0&&ConcurrentPose&&Drawn) {
            const auto Draw=CombatRenderWitness;
            DodgeTimeline.MarkDrawn(DodgeTimeline.Token);
            // Preserve the enemy's active draw witness. This separate set of
            // fields is copied into the same PNG-bound render witness below.
            CombatRenderWitness=SavedWitness;CombatRenderWitness.TriangleCount=Draw.TriangleCount;
            CombatRenderWitness.ConcurrentDodge=true;CombatRenderWitness.DodgeToken=DodgeTimeline.Token;
            CombatRenderWitness.DodgeClear=DodgeNow.Clear;CombatRenderWitness.DodgeRecovering=DodgeNow.Recovering;
            CombatRenderWitness.DodgeMeasured=DodgeFlight.Valid();CombatRenderWitness.DodgeZeroDeformation=Draw.AuthoredZeroDeformation&&Draw.AuthoredZeroBlend;
            CombatRenderWitness.DodgeRetainedHead=Draw.AuthoredRetainedHead;CombatRenderWitness.DodgeBank=Draw.AuthoredBankName;
            CombatRenderWitness.DodgeFrame=Draw.AuthoredFrameIndex;CombatRenderWitness.DodgeHead=Draw.AuthoredBankHeadVariant;
            CombatRenderWitness.DodgeBodyTriangles=Draw.AuthoredBodyTriangles;CombatRenderWitness.DodgeHeadTriangles=Draw.AuthoredHeadTriangles;
            CombatRenderWitness.DodgeProgress=DodgeNow.Progress;CombatRenderWitness.DodgeFootX=Frame.Actor.Foot.X;
            CombatRenderWitness.DodgeFootY=Frame.Actor.Foot.Y;CombatRenderWitness.DodgeHeight=Frame.Actor.Height;
            CombatRenderWitness.DodgePaintedTop=DodgePaintedTop;CombatRenderWitness.DodgeClearance=DodgeFlight.Clearance(DodgePaintedTop);CombatRenderWitness.DodgeFarLeft=DodgeFarLeft;
            LastAuthoredDrawWitness=SavedAuthored;LastAuthoredDrawFrame=SavedFrame;LastAuthoredDrawTriangles=SavedTriangles;
        } else if(!Active) {
            const int TotalTriangles=CombatRenderWitness.TriangleCount;
            CombatRenderWitness=SavedWitness;CombatRenderWitness.TriangleCount=TotalTriangles;
            LastAuthoredDrawWitness=SavedAuthored;LastAuthoredDrawFrame=SavedFrame;LastAuthoredDrawTriangles=SavedTriangles;
        }
        return Drawn;
    };
    Oval(PlayerFrame.Actor.Foot.X,Stage.FloorY,88*Stage.HumanScale,13*Stage.HumanScale,FLinearColor(0,0,0,.68f),true);
    const bool ActivePlayer=Event&&PresentedActor<0;
    const bool MissingDodge=Event&&Event->Type==AnimationId::Dodge&&!ActiveAuthored;
    const bool AuthoredPlayerDraw=DrawAuthoredActor(ConcurrentPose?ConcurrentPose:ActivePlayer&&!MissingDodge?ActiveAuthored:PlayerRest,PlayerFrame,PTint,
        ConcurrentPose?AuthoredCombatMirrored(*ConcurrentPose.Bank):ActivePlayer&&ActiveAuthored?AuthoredCombatMirrored(*ActiveAuthored.Bank):PlayerRestFlip,ActivePlayer,-1,PlayerDead);
    if(!AuthoredPlayerDraw)CombatSprite(SelectedClass,PlayerFrame.Motion,PlayerFrame.Actor.Foot.X,PlayerFrame.Actor.Foot.Y,Stage.PlayerRawHeight,PTint,HeldPose.Active?&HeldPose:nullptr,HeldPose.Active?&HeldItem:nullptr);
    for(int I=0;I<EnemyFrames.Num();++I) {
        const Fighter& E=Combat.Enemies[static_cast<size_t>(I)];const auto& Frame=EnemyFrames[I];
        const float HP=EnemyDisplayHP.IsValidIndex(I)?EnemyDisplayHP[I]:static_cast<float>(E.Health);
        Oval(Frame.Actor.Foot.X,Stage.FloorY,85*Frame.Actor.GeometryScale,13*Frame.Actor.GeometryScale,FLinearColor(0,0,0,.68f),true);
        const bool ActiveEnemy=Event&&PresentedActor==I;
        const bool AuthoredEnemyDraw=DrawAuthoredActor(ActiveEnemy?ActiveAuthored:EnemyRestSelections[I],Frame,EnemyTints[I],ActiveEnemy&&ActiveAuthored?AuthoredCombatMirrored(*ActiveAuthored.Bank):EnemyRestFlips[I],ActiveEnemy,I,DeathHasSettled(I,HP));
        if(!AuthoredEnemyDraw)CombatEnemySprite(E.Kind,Frame.Motion,Frame.Actor.Foot.X,Frame.Actor.Foot.Y,Frame.Actor.Height,EnemyTints[I]);
        FString Status;
        if(E.Stunned>0)Status=TEXT("Shackled");
        if(E.BleedTurns>0)Status+=(Status.IsEmpty()?TEXT(""):TEXT("  /  "))+FString::Printf(TEXT("Bleed %d"),E.BleedTurns);
        const FString NameplateLabel=U(E.Name)+(E.Kind==EnemyKind::Boss&&!Status.IsEmpty()?TEXT("  /  ")+Status:FString());
        const auto Nameplate=CombatHudLayout::Enemy(EnemyBases[I].Foot.X,E.Kind==EnemyKind::Boss);
        if(Ready&&E.Health>0)Button(FString::Printf(TEXT("target_%d"),I),(I==Target?TEXT(">  "):TEXT(""))+NameplateLabel,Nameplate.X,Nameplate.Y,Nameplate.W,Nameplate.H);
        else {Panel(Nameplate.X,Nameplate.Y,Nameplate.W,Nameplate.H);Center(NameplateLabel,Nameplate.X+Nameplate.W*.5f,Nameplate.Y+4,16,E.Enraged?Crimson*2:Ivory);}
        const auto HealthBox=CombatHudLayout::EnemyHealth(EnemyBases[I].Foot.X,E.Kind==EnemyKind::Boss);
        Meter(HP,static_cast<float>(E.MaxHealth),HealthBox.X,HealthBox.Y,HealthBox.W,6,true);
        if(!Status.IsEmpty()&&E.Kind!=EnemyKind::Boss){const auto StatusBox=CombatHudLayout::EnemyStatus(EnemyBases[I].Foot.X,E.Kind==EnemyKind::Boss);Panel(StatusBox.X,StatusBox.Y,StatusBox.W,StatusBox.H);Center(Status,StatusBox.X+StatusBox.W*.5f,StatusBox.Y+3,14,Gold);}
    }
    DrawCombatBlood(false);
    CombatRenderWitness.BossArena=BossArena;CombatRenderWitness.PlayerHeight=PlayerBase.Height;
    CombatRenderWitness.OrdinaryHeight=Stage.OrdinaryHeight;CombatRenderWitness.BossHeight=Stage.BossHeight;
    FString EventCaption;
    if(Event) {
        auto FrameAt=[&](int Index)->CombatStageFrame {return EnemyFrames.IsValidIndex(Index)?EnemyFrames[Index]:PlayerFrame;};
        const CombatStageFrame ActorFrame=FrameAt(PresentedActor);
        const CombatStageFrame TargetFrame=FrameAt(Event->Target);
        const auto Anchor=FindCombatPaintedAnchor(Event->Type,EventContext,Head);
        const bool AuthoredDraw=CombatRenderWitness.Authored&&ActiveAuthored;
        const bool MaterialDrawn=AuthoredDraw?ActiveAuthored.Frame->HasWeaponContact:Anchor.Valid()&&ActorFrame.Motion.Cell==(EventContext.Player?Anchor.Cell:Anchor.Cell/4);
        StagePoint Launch;
        if(AuthoredDraw) {
            const bool Stone=Event->Type==AnimationId::GuardStone||Event->Type==AnimationId::BossStone;
            const auto Release=Stone?SelectAuthoredFrame(*ActiveAuthored.Bank,GetCombatClip(Event->Type,EventContext,ReducedMotion).Release):ActiveAuthored;
            const auto& F=*Release.Frame;
            // An airborne stone departs its painted release palm; later arm
            // recovery cannot move the already launched projectile's origin.
            const auto Origin=Stone?BaseAt(Event->Actor).Foot:ActorFrame.Actor.Foot;
            const auto Point=AuthoredBodyPoint(F,F.HasWeaponContact?F.WeaponContact.X:F.Appearance.NeckX,F.HasWeaponContact?F.WeaponContact.Y:F.Appearance.NeckY,Origin.X,Origin.Y,ActorFrame.Actor.Height,1.f,AuthoredCombatMirrored(*ActiveAuthored.Bank));
            Launch={Point.X,Point.Y};
        } else Launch=MaterialDrawn?StagePaintPoint(ActorFrame,Anchor):StageDefaultLaunch(ActorFrame);
        if(Event->Actor<0&&HeldPose.Active&&IsAttackAnimation(Event->Type))Launch=CombatHeldLaunch(PlayerFrame,HeldPose,HeldItem);
        const bool Attack=IsAttackAnimation(Event->Type);
        const bool ActorEffect=Event->Type==AnimationId::BossWindup||Event->Type==AnimationId::BossEnrage;
        if(Incoming.Valid()){Launch={Incoming.FromX,Incoming.FromY};Contact.TargetHit={Incoming.WoundX,Incoming.WoundY};}
        const StagePoint Hit=Attack?Contact.TargetHit:StageDefaultLaunch(ActorEffect?ActorFrame:TargetFrame);
        const StagePoint EffectHit=Event->Type==AnimationId::BossSlam&&Contact.Painted?Contact.Ground:Hit;
        const FVector2D From(Launch.X,Launch.Y),To(EffectHit.X,EffectHit.Y);
        if(Incoming.Valid()) {
            const auto Clip=GetCombatClip(Event->Type,EventContext,ReducedMotion);
            const float Flight=DodgeTimeline.Token==Event->ReactionToken?1.f+static_cast<float>((Time-DodgeTimeline.ImpactAt)/Incoming.FlightSeconds)
                :(AnimationTime/Clip.Duration-Clip.Release)/(Clip.Impact-Clip.Release);
            const auto Point=Incoming.Sample(Flight);
            CombatRenderWitness.ProjectileFlight=Flight;CombatRenderWitness.ProjectileCenterX=Point.X;CombatRenderWitness.ProjectileCenterY=Point.Y;
            CombatRenderWitness.ProjectileRadiusX=Incoming.RadiusX;CombatRenderWitness.ProjectileRadiusY=Incoming.RadiusY;
            // Failed attacks end exactly at first physical contact; successful
            // stones continue completely past the authored duck before recovery.
            if(Flight>=0&&(Flight<=1||SuccessfulReaction)&&Point.X+Incoming.RadiusX>0) {
                if(Event->Type==AnimationId::AcolyteHex)Art(TEXT("combat_effects_atlas"),0,Point.X-Incoming.RadiusX,Point.Y-Incoming.RadiusY,Incoming.RadiusX*2,Incoming.RadiusY*2,FLinearColor::White,180.f);
                else PictureRegion(TEXT("stone_projectile"),Point.X-Incoming.RadiusX,Point.Y-Incoming.RadiusY,Incoming.RadiusX*2,Incoming.RadiusY*2,
                    221.f/1448.f,128.f/1086.f,1068.f/1448.f,863.f/1086.f,FLinearColor::White);
            }
        } else if(!Attack||ActiveMotion.EffectWeight>0)DrawEffects(*Event,Attack?ActiveMotion.EffectProgress:P,From,To,Contact.AttackScale,Contact.TargetScale,Stage.FloorY);
        CombatRenderWitness.Cell=ActorFrame.Motion.Cell;CombatRenderWitness.NextCell=ActorFrame.Motion.NextCell;CombatRenderWitness.PoseBlend=ActorFrame.Motion.PoseBlend;
        CombatRenderWitness.Travel=ActorFrame.Motion.Travel;CombatRenderWitness.Phase=ActorFrame.Motion.Phase;CombatRenderWitness.ImpactPulse=ActorFrame.Motion.ImpactPulse;
        if(AuthoredDraw) {
            CombatRenderWitness.HandX=(Launch.X-ActorFrame.Actor.Foot.X)/ActorFrame.Actor.Height;
            CombatRenderWitness.HandY=(ActorFrame.Actor.Foot.Y-Launch.Y)/ActorFrame.Actor.Height;
            CombatRenderWitness.HeadX=(CombatRenderWitness.AuthoredNeckX-ActorFrame.Actor.Foot.X)/ActorFrame.Actor.Height;
            CombatRenderWitness.HeadY=(ActorFrame.Actor.Foot.Y-CombatRenderWitness.AuthoredNeckY)/ActorFrame.Actor.Height;
        } else {
            const auto Hand=DeformCombatVertex(ActorFrame.Motion.Rig,.29f,.55f),HeadAt=DeformCombatVertex(ActorFrame.Motion.Rig,0,.94f);
            CombatRenderWitness.HandX=Hand.X;CombatRenderWitness.HandY=Hand.Y;CombatRenderWitness.HeadX=HeadAt.X;CombatRenderWitness.HeadY=HeadAt.Y;
        }
        CombatRenderWitness.PaintedContact=Contact.Painted&&MaterialDrawn;CombatRenderWitness.MaterialX=Launch.X;CombatRenderWitness.MaterialY=Launch.Y;
        CombatRenderWitness.ContactTargetX=Contact.TargetHit.X;CombatRenderWitness.ContactTargetY=Contact.TargetHit.Y;
        CombatRenderWitness.GroundContactX=Contact.Ground.X;CombatRenderWitness.GroundContactY=Contact.Ground.Y;
        CombatRenderWitness.AttackScale=Contact.AttackScale;CombatRenderWitness.TargetScale=Contact.TargetScale;
        CombatRenderWitness.EffectFromX=Launch.X;CombatRenderWitness.EffectFromY=Launch.Y;CombatRenderWitness.EffectToX=EffectHit.X;CombatRenderWitness.EffectToY=EffectHit.Y;
        CombatRenderWitness.Target=Event->Target;CombatRenderWitness.TargetFootX=TargetFrame.Actor.Foot.X;CombatRenderWitness.TargetFootY=TargetFrame.Actor.Foot.Y;CombatRenderWitness.TargetHeight=TargetFrame.Actor.Height;
        if(Event->Type==AnimationId::UnarmedStrike&&Event->Actor<0&&(AuthoredDraw?MaterialDrawn:PlayerFrame.Motion.Cell==9)) {
            CombatRenderWitness.PaintedFist=true;CombatRenderWitness.PaintedFistX=Launch.X;CombatRenderWitness.PaintedFistY=Launch.Y;
            CombatRenderWitness.FistTargetX=Contact.TargetHit.X;CombatRenderWitness.FistTargetY=Contact.TargetHit.Y;
        }
        CombatRenderWitness.Type=Event->Type;CombatRenderWitness.Actor=Event->Actor;CombatRenderWitness.PresentedActor=PresentedActor;CombatRenderWitness.EventIndex=AnimationIndex;
        CombatRenderWitness.EventTime=AnimationTime;CombatRenderWitness.Progress=P;
        EventCaption=Event->Check.Rolled&&Event->Check.Intent==AttackIntent::CriticalAttempt
            ?(Event->Action==ActionId::RangedAttack?TEXT("Critical ranged attempt"):TEXT("Critical melee attempt"))
            :U(Event->Label.empty()?AnimationName(Event->Type):Event->Label.c_str());
    }
    R(0,536,1280,184,FLinearColor(.001f,.002f,.003f,.88f));
    const auto StatusBox=CombatHudLayout::Status;Panel(StatusBox.X,StatusBox.Y,StatusBox.W,StatusBox.H);
    T(CharacterName.Len()>25?CharacterName.Left(23)+TEXT("..."):CharacterName,30,558,18,Ivory);
    T(U(ClassName(Combat.Class))+FString::Printf(TEXT("  /  Level %d"),Combat.Player.Level),30,584,13,Muted);
    T(TEXT("Health"),30,608,14,Ivory);
    T(FString::Printf(TEXT("%d / %d"),FMath::Max(0,FMath::RoundToInt(DisplayHP)),Combat.Player.MaxHealth),174,608,14,Ivory);
    Meter(DisplayHP,static_cast<float>(Combat.Player.MaxHealth),30,628,230,6,false);
    T(U(ResourceName(Combat.Class)),30,650,14,Ivory);
    T(FString::Printf(TEXT("%d / %d"),FMath::Max(0,FMath::RoundToInt(DisplayResource)),Combat.Player.MaxResource),174,650,14,Ivory);
    Meter(DisplayResource,static_cast<float>(Combat.Player.MaxResource),30,670,230,SelectedClass==0?7:SelectedClass==1?8:9,false);
    CombatForecastDrawWitness.Ready=Ready;
    if(Ready) {
        const auto Commands=CombatHudLayout::Commands,Detail=CombatHudLayout::Detail;
        Panel(Commands.X,Commands.Y,Commands.W,Commands.H);Panel(Detail.X,Detail.Y,Detail.W,Detail.H);
        T(CombatMenu==0?TEXT("Actions"):CombatMenu==3?TEXT("Attack"):CombatMenu==1?TEXT("Class powers"):TEXT("Supplies"),302,558,17,Gold);
        T(TEXT("Choose / Enter / A"),548,562,12,Muted);
        int LivingTargets=0;for(const auto& Enemy:Combat.Enemies)if(Enemy.Health>0)++LivingTargets;
        if(LivingTargets>1)T(TEXT("Tab / RB: target"),210,51,11,Muted);
        auto CommandButton=[&](unsigned Slot,const FString& Id,const FString& Label,bool Enabled=true) {
            const auto Bounds=CombatHudLayout::Command(Slot);Button(Id,Label,Bounds.X,Bounds.Y,Bounds.W,Bounds.H,Enabled);
        };
        auto FocusedId=[&]() {
            if(!MouseNavigation)return Buttons.IsValidIndex(Focus)?Buttons[Focus].Id:FString();
            float MX=0,MY=0;GetOwningPlayerController()->GetMousePosition(MX,MY);const FVector2D Pointer((MX-OX)/S,(MY-OY)/S);
            for(const FDemoButton& Control:Buttons)if(Pointer.X>=Control.Pos.X&&Pointer.X<=Control.Pos.X+Control.Size.X&&Pointer.Y>=Control.Pos.Y&&Pointer.Y<=Control.Pos.Y+Control.Size.Y)return Control.Id;
            return FString();
        };
        auto Summary=[&](ActionId Action) -> FString {
            switch(Action) {
            case ActionId::Attack:return Combat.Unarmed?TEXT("Strike one enemy with your fists."):TEXT("Strike one enemy with your class weapon.");
            case ActionId::RangedAttack:return TEXT("Fire your secondary weapon and build resource.");
            case ActionId::Bite:return TEXT("Bite one enemy, drawing Blood and Health.");
            case ActionId::BloodProjectile:return TEXT("Hurl a lance of blood at one enemy.");
            case ActionId::LifeSiphon:return TEXT("Steal an enemy's Health.");
            case ActionId::Scratch:return TEXT("Rake one enemy with claws and build Rage.");
            case ActionId::SavageBite:return TEXT("Bite, restore Health, and inflict bleeding.");
            case ActionId::RendingCleave:return TEXT("Deliver a heavy axe strike.");
            case ActionId::SoulBolt:return TEXT("Fire a concentrated bolt of souls.");
            case ActionId::StaffStrike:return TEXT("Strike with your staff and recover Magic.");
            case ActionId::GraveDrain:return TEXT("Drain Health and recover Magic.");
            case ActionId::SoulShackle:return TEXT("Damage an enemy and deny a survivor its next action.");
            case ActionId::NightsVerdict:return TEXT("Unleash a devastating death spell.");
            case ActionId::Defend:return TEXT("Brace against the enemy turn and recover resource.");
            case ActionId::HealingDraught:return TEXT("Drink one healing draught.");
            case ActionId::ResourceTonic:return TEXT("Drink one resource tonic.");
            case ActionId::Flee:return TEXT("Escape this encounter.");
            }
            return FString();
        };
        if(CombatMenu==0) {
            const TCHAR* Ids[]={TEXT("attack"),TEXT("skills"),TEXT("defend"),TEXT("items"),TEXT("flee")};
            const TCHAR* Labels[]={TEXT("1  Attack"),TEXT("2  Skills"),TEXT("3  Defend"),TEXT("4  Items"),TEXT("5  Flee")};
            for(unsigned I=0;I<5;++I)CommandButton(I,Ids[I],I==0&&Combat.Unarmed?TEXT("1  Fists"):Labels[I],I!=4||Combat.FleeAllowed());
        } else if(CombatMenu==3) {
            CommandButton(0,TEXT("melee"),Combat.Unarmed?TEXT("1  Normal / Fists"):TEXT("1  Normal / Melee"),Combat.CanUse(ActionId::Attack));
            CommandButton(1,TEXT("ranged"),TEXT("2  Ranged"),Combat.CanUse(ActionId::RangedAttack));
            CommandButton(2,TEXT("critical_melee"),TEXT("3  Critical / Melee"),Combat.CanUse(ActionId::Attack));
            CommandButton(3,TEXT("critical_ranged"),TEXT("4  Critical / Ranged"),Combat.CanUse(ActionId::RangedAttack));
            CommandButton(4,TEXT("combatback"),TEXT("Back / Esc / B"));
        } else {
            const auto Choices=CombatMenu==1?ClassActions(Combat.Class,3):std::vector<ActionId>{ActionId::HealingDraught,ActionId::ResourceTonic};
            for(unsigned I=0;I<Choices.size();++I) {
                const auto Action=Choices[I];FString Label=FString::Printf(TEXT("%u  "),I+1)+U(ActionName(Action));
                if(CombatMenu==1)Label+=FString::Printf(TEXT("  [%d]"),Combat.ActionCost(Action));
                else Label+=FString::Printf(TEXT("  x%d"),I==0?Combat.HealingDraughts:Combat.ResourceTonics);
                if(Combat.RequiredLevel(Action)>Combat.Player.Level)Label+=FString::Printf(TEXT("  Lv%d"),Combat.RequiredLevel(Action));
                CommandButton(I,FString::Printf(TEXT("action_%d"),static_cast<int>(Action)),Label,Combat.CanUse(Action));
            }
            CommandButton(5,TEXT("combatback"),TEXT("Back / Esc / B"));
        }
        const FString Focused=FocusedId();
        FString Heading=TEXT("Choose an action"),Description=TEXT("Point to a command or use Up / Down to inspect it.");
        ActionId Described=ActionId::Attack;AttackIntent DescribedIntent=AttackIntent::Normal;bool ConcreteAction=false;
        if(Focused==TEXT("attack")){Heading=TEXT("Attack");Description=TEXT("Choose a normal, ranged, or critical attack.");}
        else if(Focused==TEXT("skills")){Heading=TEXT("Class powers");Description=TEXT("Choose an innate power. Resource costs appear beside each skill.");}
        else if(Focused==TEXT("items")){Heading=TEXT("Supplies");Description=TEXT("Choose a healing draught or resource tonic.");}
        else if(Focused==TEXT("combatback")){Heading=TEXT("Back");Description=TEXT("Return to commands without spending your turn.");}
        else if(Focused==TEXT("defend")||Focused==TEXT("flee")){ConcreteAction=true;Described=Focused==TEXT("defend")?ActionId::Defend:ActionId::Flee;}
        else if(Focused==TEXT("melee")||Focused==TEXT("ranged")||Focused==TEXT("critical_melee")||Focused==TEXT("critical_ranged")) {
            ConcreteAction=true;Described=Focused.EndsWith(TEXT("ranged"))?ActionId::RangedAttack:ActionId::Attack;
            DescribedIntent=Focused.StartsWith(TEXT("critical_"))?AttackIntent::CriticalAttempt:AttackIntent::Normal;
        } else if(Focused.StartsWith(TEXT("action_"))) {
            const auto Choices=CombatMenu==1?ClassActions(Combat.Class,3):std::vector<ActionId>{ActionId::HealingDraught,ActionId::ResourceTonic};
            for(const auto Action:Choices)if(Focused==FString::Printf(TEXT("action_%d"),static_cast<int>(Action))){ConcreteAction=true;Described=Action;break;}
        } else if(Focused.StartsWith(TEXT("target_"))) {Heading=TEXT("Choose your target");Description=TEXT("Select a living enemy, then choose an action below.");}
        if(ConcreteAction) {
            Heading=Described==ActionId::Attack&&Combat.Unarmed?TEXT("Fists"):U(ActionName(Described));Description=Summary(Described);
            if(DescribedIntent==AttackIntent::CriticalAttempt){Heading=Described==ActionId::RangedAttack?TEXT("Critical / Ranged"):TEXT("Critical / Melee");Description=TEXT("Attempt a critical strike. Check the odds before committing.");}
            if(!Combat.CanUse(Described))Description=U(Combat.UnavailableReason(Described));
        }
        CombatDescription=Description;CombatForecastDrawWitness.Heading=Heading;CombatForecastDrawWitness.Description=Description;
        CombatForecastDrawWitness.Concrete=ConcreteAction;CombatForecastDrawWitness.Action=static_cast<int>(Described);CombatForecastDrawWitness.Target=Target;
        T(Heading,754,558,21,Ivory);
        const int Cost=ConcreteAction?Combat.ActionCost(Described):0;
        if(Cost>0){CombatForecastDrawWitness.CaptureText=4;T(FString::Printf(TEXT("%d "),Cost)+U(ResourceName(Combat.Class)),1120,564,14,Gold);CombatForecastDrawWitness.CaptureText=0;}
        CombatForecastDrawWitness.CaptureText=3;
        const auto DescriptionBox=CombatHudLayout::Description;
        Wrap(Description,DescriptionBox.X,DescriptionBox.Y,DescriptionBox.W,14,ConcreteAction&&!Combat.CanUse(Described)?Crimson*1.9f:Muted);CombatForecastDrawWitness.CaptureText=0;
        if(ConcreteAction) {
            const auto Forecast=Combat.ForecastAction(Described,Target,DescribedIntent);CombatForecastDrawWitness.Values=Forecast;
            if(Forecast.Available) {
                auto Range=[](int Low,int High){return Low==High?FString::FromInt(Low):FString::Printf(TEXT("%d-%d"),Low,High);};
                TArray<FString> Outcomes;
                if(Forecast.UsesD20) {
                    Outcomes.Add(FString::Printf(TEXT("d20: %d%% hit / %d%% critical / DC %d"),Forecast.HitChancePercent,Forecast.CriticalChancePercent,Forecast.DC));
                    Outcomes.Add(TEXT("On hit ")+Range(Forecast.OnHitDamageMin,Forecast.OnHitDamageMax)+TEXT(" / Critical ")+Range(Forecast.CriticalDamageMin,Forecast.CriticalDamageMax));
                } else if(Forecast.DamageMax>0)Outcomes.Add(TEXT("Damage ")+Range(Forecast.DamageMin,Forecast.DamageMax));
                if(Forecast.CanTriggerBossTransition)Outcomes.Add(TEXT("May break into the lower ward"));
                if(Forecast.GuaranteedKill)Outcomes.Add(TEXT("Defeats target"));else if(Forecast.CanKill)Outcomes.Add(TEXT("May defeat target"));
                if(Forecast.HealingMax>0)Outcomes.Add(TEXT("Heal ")+Range(Forecast.HealingMin,Forecast.HealingMax));
                if(Forecast.ResourceGain>0)Outcomes.Add(TEXT("+")+Range(Forecast.ResourceGainMin,Forecast.ResourceGain)+TEXT(" ")+U(ResourceName(Combat.Class)));
                if(Forecast.BleedTurnsMax>0)Outcomes.Add(FString::Printf(TEXT("Bleed %d x%d%s"),Forecast.BleedDamage,Forecast.BleedTurnsMax,Forecast.BleedTurnsMin==0?TEXT(" if alive"):TEXT("")));
                if(Forecast.DeniedActionsMax>0)Outcomes.Add(Forecast.DeniedActionsMin==0?TEXT("Survivor loses next action"):TEXT("Denies next enemy action"));
                if(Forecast.Defending)Outcomes.Add(TEXT("60% less damage this turn"));
                if(Forecast.Escapes)Outcomes.Add(TEXT("Leave battle; no XP reward"));
                CombatForecastDrawWitness.Text=FString::Join(Outcomes,TEXT("  |  "));CombatForecastDrawWitness.Visible=!CombatForecastDrawWitness.Text.IsEmpty();
                CombatForecastDrawWitness.CaptureText=1;const auto ForecastBox=CombatHudLayout::Forecast;
                Wrap(CombatForecastDrawWitness.Text,ForecastBox.X,ForecastBox.Y,ForecastBox.W,13,Ivory);CombatForecastDrawWitness.CaptureText=0;
            }
        }
    }
    FString Telegraph;
    if(Ready)for(const auto& Enemy:Combat.Enemies) {
        if(Enemy.HeavyTelegraphed)Telegraph=TEXT("Heavy attack incoming. Defend reduces damage by 60%.");
        if(Enemy.SlamTelegraphed)Telegraph=TEXT("The Unchained is preparing a slam. Defend.");
    }
    const bool Bark=DialogueTime>0&&Subtitles;
    const bool CombatToast=ToastTime>0&&!Toast.IsEmpty();
    FString LastResult=Combat.Log.empty()?FString():U(Combat.Log.back());
    if(LastResult.StartsWith(TEXT("One action per turn")))LastResult.Empty();
    const FString BattleLine=Bark?Speaker+TEXT(": ")+Dialogue:!EventCaption.IsEmpty()?EventCaption:CombatToast?Toast:!Telegraph.IsEmpty()?Telegraph:LastResult;
    CombatForecastDrawWitness.CaptionSource=Bark?TEXT("dialogue"):!EventCaption.IsEmpty()?TEXT("event"):CombatToast?TEXT("toast"):!Telegraph.IsEmpty()?TEXT("telegraph"):LastResult.IsEmpty()?TEXT("none"):TEXT("log");
    CombatForecastDrawWitness.EventCaption=EventCaption;
    FString Caption=BattleLine;Caption.ReplaceInline(TEXT("\n"),TEXT("  "));
    CombatForecastDrawWitness.Caption=Caption;
    if(!Caption.IsEmpty()) {
        Panel(140,481,1000,54);CombatForecastDrawWitness.CaptureText=2;const auto CaptionBox=CombatHudLayout::Caption;
        Wrap(Caption,CaptionBox.X,CaptionBox.Y,CaptionBox.W,15,Bark?Ivory:!Telegraph.IsEmpty()?FLinearColor(1,.55f,.3f,1):Gold);CombatForecastDrawWitness.CaptureText=0;
    }
    if(ScreenTime<.65f) {float A=1-ScreenTime/.65f;for(int I=0;I<12;++I)R(0,I*60.f,1280*A,61,FLinearColor(.05f,.002f,.008f,A));}
}
void AMaledictionHUD::DrawCombatBlood(bool GroundOnly)
{
    auto GroundStain=[&](const CombatGroundStain& Stain,bool Historical) {
        const float R=Stain.Radius;
        Art(TEXT("ui_items_vfx_atlas"),8,Stain.X-R*1.6f,Stain.Y-R*.55f,R*3.2f,R*1.1f,FLinearColor(.42f+Stain.Shade*.15f,.30f,.30f,.82f),Stain.Rotation);
        ++CombatRenderWitness.BloodStainCount;
        if(Historical)++CombatRenderWitness.HistoricalBloodStains;
    };
    if(GroundOnly)for(const auto& Stain:BloodHistory.Stains())GroundStain(Stain,true);
    if(Combat.LastAnimations.empty())return;
    const bool Archive=GroundOnly&&AnimationIndex<0&&BloodHistory.BeginArchive(Combat.Round);
    const bool AlreadyArchived=GroundOnly&&!Archive&&BloodHistory.IsArchived(Combat.Round);
    bool BossArena=false;for(const auto& E:Combat.Enemies)BossArena|=E.Kind==EnemyKind::Boss;
    const CombatStageLayout Stage=MakeCombatStageLayout(BossArena);
    const CombatAnimationContext PlayerContext{Combat.Class,EnemyKind::Guard,true,Flags.Contains(TEXT("ranged"))};
    auto ActorAt=[&](int Index) {
        if(Index<0||Index>=static_cast<int>(Combat.Enemies.size()))return MakeCombatActor(Stage,PlayerContext);
        return MakeCombatActor(Stage,{Combat.Class,Combat.Enemies[static_cast<size_t>(Index)].Kind,false,false},Index,static_cast<int>(Combat.Enemies.size()));
    };
    auto Context=[&](const AnimationEvent& E) {
        auto C=ActorAt(E.Actor).Context;C.Ranged=E.Actor<0&&E.Action==ActionId::RangedAttack;return C;
    };
    const int Current=AnimationIndex<0?static_cast<int>(Combat.LastAnimations.size()):AnimationIndex;
    for(int I=0;I<static_cast<int>(Combat.LastAnimations.size());++I) {
        const AnimationEvent& Damage=Combat.LastAnimations[static_cast<size_t>(I)];
        if((Damage.Type!=AnimationId::Hurt&&Damage.Type!=AnimationId::Bleed)||Damage.Amount<=0)continue;
        int Source=I;
        for(int J=I-1;J>=0;--J) {
            const AnimationEvent& Candidate=Combat.LastAnimations[static_cast<size_t>(J)];
            if(IsAttackAnimation(Candidate.Type)) {if(Candidate.Actor==Damage.Actor)Source=J;break;}
        }
        if(Source>Current)continue;
        const AnimationEvent& SourceEvent=Combat.LastAnimations[static_cast<size_t>(Source)];
        const auto SourceContext=Context(SourceEvent);
        const auto TargetActor=ActorAt(Damage.Target);
        const auto Clip=GetCombatClip(SourceEvent.Type,SourceContext,ReducedMotion);
        float Age=AnimationIndex<0?8.f:AnimationTime;
        if(AnimationIndex>=0) {
            for(int J=Source;J<Current;++J)Age+=AnimationDuration(Combat.LastAnimations[static_cast<size_t>(J)]);
            if(IsAttackAnimation(SourceEvent.Type))Age-=Clip.Duration*Clip.Impact;
        }
        if(Age<0)continue;
        auto SourceActor=ActorAt(SourceEvent.Actor);SourceActor.Context=SourceContext;
        CombatStageContact Contact;
        const auto AuthoredImpact=SampleAuthoredCombat(SourceEvent.Type,SourceContext,Clip.Duration*Clip.Impact,SourceContext.Player&&Combat.Unarmed&&!SourceContext.Ranged,ReducedMotion,SourceContext.Player?Head:0);
        if(AuthoredImpact) {
            const auto Motion=SampleAuthoredMotion(AuthoredImpact,SourceEvent.Type,SourceContext,Clip.Duration*Clip.Impact,ReducedMotion);
            Contact=ResolveAuthoredStageContact(Stage,SourceActor,TargetActor,SourceEvent.Type,*AuthoredImpact.Frame,Motion,AuthoredCombatMirrored(*AuthoredImpact.Bank));
        } else {
            const auto Impact=SampleStageMotion(Stage,SourceEvent.Type,SourceContext,Clip.Duration*Clip.Impact,TargetActor.Height,ReducedMotion,Head);
            Contact=ResolveStageContact(Stage,SourceActor,TargetActor,SourceEvent.Type,Impact,FindCombatPaintedAnchor(SourceEvent.Type,SourceContext,Head));
        }
        if(SourceEvent.ReactionToken) {
            const auto Incoming=IncomingProjectileFlight(SourceEvent);
            if(Incoming.Valid())Contact.TargetHit={Incoming.WoundX,Incoming.WoundY};
        }
        const float X=Contact.TargetHit.X,Y=Contact.TargetHit.Y,Direction=Damage.Actor<0?1.f:-1.f;
        CombatRenderWitness.BloodOriginX=X;CombatRenderWitness.BloodOriginY=Y;CombatRenderWitness.BloodGroundY=Stage.FloorY;
        const std::uint32_t Seed=static_cast<std::uint32_t>((Combat.Round+1)*713+I*971+(Damage.Target+2)*37);
        const int Count=BloodParticleCount(Damage.Amount,false);
        const int GroundStep=FMath::Max(1,Count/8);
        const float Strength=FMath::Clamp(Damage.Amount/30.f,.3f,1.35f);
        for(int Particle=0;Particle<Count;++Particle) {
            const BloodDrop D=SampleStageBloodDrop(Stage,Contact,Seed,Particle,Age,Direction,Strength);
            const float Shade=BloodNoise(Seed,Particle,3);
            if(GroundOnly&&D.Landed&&!AlreadyArchived&&Particle%GroundStep==0&&Particle/GroundStep<8) {
                const float CX=X+D.FloorX,CY=Y+D.FloorY,R=D.StainRadius;
                const CombatGroundStain Stain{CX,CY,R,Shade,BloodNoise(Seed,Particle,4)*360.f};
                GroundStain(Stain,false);if(Archive)BloodHistory.Add(Stain);
            }
            if(!GroundOnly&&!D.Landed&&D.Alpha>0) {
                const float Angle=FMath::RadiansToDegrees(FMath::Atan2(D.Y-D.TrailY,D.X-D.TrailX));
                Art(TEXT("ui_items_vfx_atlas"),9,X+D.X-D.Radius*2,Y+D.Y-D.Radius,D.Radius*4,D.Radius*2,FLinearColor(.85f,.65f,.65f,D.Alpha),Angle);
                ++CombatRenderWitness.BloodParticleCount;
            }
        }
        if(!GroundOnly&&Age<.20f&&!ReducedMotion) {
            const float Expansion=Age/.20f,Size=(35+Expansion*105)*Contact.TargetScale;
            Art(TEXT("ui_items_vfx_atlas"),9,X-Size*.5f,Y-Size*.35f,Size,Size*.7f,FLinearColor(.85f,.68f,.68f,(1-Expansion)*.75f),Direction>0?0.f:180.f);
        }
    }
}

void AMaledictionHUD::DrawEffects(const AnimationEvent& E,float P,FVector2D From,FVector2D To,float AttackScale,float TargetScale,float FloorY)
{
    const float Wave=FMath::Sin(P*PI),X=static_cast<float>(To.X),Y=static_cast<float>(To.Y);
    auto Effect=[&](int Cell,float PX,float PY,float W,float H,float Alpha,float Rotation=0.f,FLinearColor Tint=FLinearColor::White) {
        Tint.A*=Alpha;Art(TEXT("ui_items_vfx_atlas"),Cell,PX-W*.5f,PY-H*.5f,W,H,Tint,Rotation);
    };
    auto PaintedEffect=[&](int Cell,FVector2D At,float Width,float Alpha,float Rotation=0.f,FLinearColor Tint=FLinearColor::White) {
        const auto* Rect=FindVisualTextureRect("combat_effects_atlas",Cell);if(!Rect)return;
        const float Height=Width*Rect->Height()/Rect->Width();Tint.A*=FMath::Clamp(Alpha,0.f,1.f);
        Art(TEXT("combat_effects_atlas"),Cell,At.X-Width*.5f,At.Y-Height*.5f,Width,Height,Tint,Rotation);
    };
    if(E.Type==AnimationId::GuardStone||E.Type==AnimationId::BossStone) {
        const FVector2D At=FMath::Lerp(From,To,P)+FVector2D(0,-FMath::Sin(P*PI)*96.f);
        const float Size=E.Type==AnimationId::BossStone?60.f:30.f;
        PictureRegion(TEXT("stone_projectile"),At.X-Size*.5f,At.Y-Size*.404f,Size,Size*.808f,221.f/1448.f,128.f/1086.f,1068.f/1448.f,863.f/1086.f,FLinearColor::White);return;
    }
    if(E.Actor<0&&E.Action==ActionId::RangedAttack&&(E.Type==AnimationId::DaggerSlash||E.Type==AnimationId::AxeChop||E.Type==AnimationId::StaffStrike)) {
        const FVector2D Direction=(To-From).GetSafeNormal(),Tip=FMath::Lerp(From,To,P);
        const float Angle=FMath::RadiansToDegrees(FMath::Atan2(Direction.Y,Direction.X));
        if(SelectedClass==2) {
            for(int I=2;I>=1;--I)PaintedEffect(0,Tip-Direction*(27.f*I*AttackScale),27*AttackScale,.16f/I,Angle);
            PaintedEffect(0,Tip-Direction*30*AttackScale,70*AttackScale,.86f,Angle);return;
        }
        const float Length=(SelectedClass==0?68.f:52.f)*AttackScale;
        // The painted arrow/bolt points right. Its metal tip reaches contact,
        // rather than sending a menu-arrow icon through the opponent.
        PaintedEffect(SelectedClass==0?2:3,Tip-Direction*Length*.5f,Length,P>.96f?(1-P)/.04f:1.f,Angle);return;
    }
    switch(E.Type) {
        case AnimationId::DaggerSlash:case AnimationId::AxeChop:case AnimationId::StaffStrike:case AnimationId::GuardBaton:case AnimationId::PrisonerShiv:
            Effect(15,X,Y,(E.Type==AnimationId::AxeChop?190.f:145.f)*AttackScale,190*AttackScale,Wave*.85f,-35+P*65);break;
        case AnimationId::RendingCleave:
            Effect(15,X,Y,230*AttackScale,225*AttackScale,Wave*.90f,-55+P*110);
            Effect(11,X-12*AttackScale,FloorY,85*AttackScale,32*AttackScale,Wave*.24f);break;
        case AnimationId::WolfScratch:case AnimationId::UndeadClaw:case AnimationId::InfectedLunge:
            for(int I=0;I<3;++I)Effect(15,X+(-30+I*27)*AttackScale,Y,50*AttackScale,175*AttackScale,Wave*.85f,-12.f+I*7);break;
        case AnimationId::VampireBite:case AnimationId::SavageBite:
            Effect(9,X,Y,110*AttackScale,85*AttackScale,Wave*.75f,E.Actor<0?0.f:180.f);break;
        case AnimationId::BloodProjectile:
            for(int I=4;I>=0;--I) {const float Q=FMath::Clamp(P-I*.025f,0.f,1.f);const FVector2D At=FMath::Lerp(From,To,Q);Effect(9,At.X,At.Y-FMath::Sin(Q*PI)*35*AttackScale,(60-I*8.f)*AttackScale,(32-I*4.f)*AttackScale,(1-I*.17f)*.85f);}
            break;
        case AnimationId::SoulBolt:case AnimationId::AcolyteHex: {
            const FVector2D Direction=(To-From).GetSafeNormal();
            const float Angle=FMath::RadiansToDegrees(FMath::Atan2(Direction.Y,Direction.X));
            const FVector2D At=FMath::Lerp(From,To,P);
            // One organic wraith with two separated fading wisps keeps the
            // painted face legible and avoids a rectangular overlapping slab.
            for(int I=2;I>=1;--I)PaintedEffect(0,At-Direction*(34.f*I*AttackScale),32*AttackScale,.18f/I,Angle);
            PaintedEffect(0,At-Direction*38*AttackScale,88*AttackScale,.88f,Angle);break;
        }
        case AnimationId::LifeSiphon:case AnimationId::GraveDrain:
            for(int I=0;I<7;++I) {const float Q=FMath::Fmod(P+I/7.f,1.f);FVector2D At=FMath::Lerp(To,From,Q);At.Y+=FMath::Sin(Q*PI*3)*18*AttackScale;
                if(E.Type==AnimationId::GraveDrain)PaintedEffect(0,At,30*AttackScale,.62f,180.f);
                else Effect(9,At.X,At.Y,24*AttackScale,12*AttackScale,.67f,180.f);
            }
            break;
        case AnimationId::SoulShackle:case AnimationId::Stunned:
            for(int I=0;I<8;++I) {const float A=I*PI*2/8+P*2;Art(TEXT("social_marker_atlas"),15,X+FMath::Cos(A)*60*TargetScale-13*TargetScale,Y+FMath::Sin(A)*85*TargetScale-16*TargetScale,26*TargetScale,32*TargetScale,FLinearColor(.45f,.9f,.62f,Wave),FMath::RadiansToDegrees(A));}
            break;
        case AnimationId::NightsVerdict: {
            const float Swell=.72f+.28f*Wave;
            // A single torn-edge spectral congregation stays around the torso;
            // its original aspect is retained, clear of names and health bars.
            PaintedEffect(1,FVector2D(X,Y-8*TargetScale),178*TargetScale*Swell,Wave*.82f,-8+16*P);
            for(int I=0;I<3;++I) {const float A=I*PI*2/3+P*2.8f;const float Radius=(66-24*P)*TargetScale;
                PaintedEffect(0,FVector2D(X+FMath::Cos(A)*Radius,Y+FMath::Sin(A)*Radius*.72f),46*TargetScale,Wave*.62f,165+FMath::RadiansToDegrees(A)*.12f);
            }break;
        }
        case AnimationId::BossSlam:
            for(int I=0;I<10;++I) {const float A=I*PI*2/10;Effect(11,X+FMath::Cos(A)*P*190,Y+FMath::Sin(A)*P*35,60+P*50,35+P*25,(1-P)*.65f,I*27.f);}
            break;
        case AnimationId::BossFist:
            Effect(11,X,Y,75+P*70,48+P*38,(1-P)*.72f,-25+P*60);break;
        case AnimationId::Defend:
            Effect(10,X,Y+25*TargetScale,110*TargetScale,125*TargetScale,Wave*.12f,0,FLinearColor(.55f,.75f,1,1));break;
        case AnimationId::Hurt:case AnimationId::Bleed:case AnimationId::Heal:case AnimationId::Resource:
            Center(U(E.Label),X,Y-(80+P*70)*TargetScale,34*TargetScale,E.Type==AnimationId::Heal?FLinearColor(.3f,1,.5f,1):E.Type==AnimationId::Resource?Gold:FLinearColor(1,.35f,.28f,1));break;
        case AnimationId::LevelUp:case AnimationId::Victory:
            for(int I=0;I<16;++I) {const float A=I*PI*2/16;Effect(14,640+FMath::Cos(A)*P*400,350+FMath::Sin(A)*P*200,22,38,1-P,I*23.f);}
            Center(E.Type==AnimationId::LevelUp?TEXT("LEVEL UP"):TEXT("VICTORY"),640,260,48,Gold);break;
        case AnimationId::BossEnrage:case AnimationId::BossWindup:
            Effect(14,X,Y,210,385,Wave*.25f,0,FLinearColor(1,.28f,.22f,1));break;
        default:break;
    }
}

void AMaledictionHUD::DrawOverlay()
{
    Buttons.Reset(); // A modal owns input; exploration controls stay behind it.
    R(0,0,1280,720,FLinearColor(0,0,0,.74f));
    if(Screen==EDemoScreen::Settings) {DrawSettings();return;}
    if(Screen==EDemoScreen::Inventory) {DrawInventory();return;}
    if(Screen==EDemoScreen::Journal) {DrawJournal();return;}
    Panel(425,100,430,510,true);
    if(Screen==EDemoScreen::Defeat) {
        Center(TEXT("THE DARK TAKES YOU"),640,145,27,Crimson*1.6f);Rule(452,190,376,Gold);Wrap(TEXT("The prison does not forgive. Return to the encounter with restored supplies, or load your last save."),465,213,350,20,Ivory);
        Button(TEXT("retry"),TEXT("Retry encounter"),475,350,330,48);Button(TEXT("load"),TEXT("Load last save"),475,410,330,48);Button(TEXT("main"),TEXT("Main menu"),475,470,330,48);
    } else {
        Center(TEXT("A MOMENT'S REPRIEVE"),640,135,25,Ivory);
        Rule(452,182,376,Gold);
        Button(TEXT("resume"),TEXT("Resume"),475,208,330,43);Button(TEXT("save"),TEXT("Save game  [F5]"),475,263,330,43);Button(TEXT("load"),TEXT("Load game  [F9]"),475,318,330,43);
        Button(TEXT("inventory"),TEXT("Inventory & equipment"),475,373,330,43);Button(TEXT("settings"),TEXT("Settings"),475,428,330,43);Button(TEXT("main"),TEXT("Main menu"),475,483,330,43);
        Center(TEXT("Movement pauses while this menu is open."),640,566,14,Muted);
    }
}
void AMaledictionHUD::DrawSettings()
{
    Panel(225,65,830,600,true);Center(TEXT("SETTINGS"),640,100,34,Ivory);Rule(260,151,760,Gold);
    const TCHAR* Names[]={TEXT("Music"),TEXT("Sound effects"),TEXT("Voice")};const TCHAR* Ids[]={TEXT("music"),TEXT("fx"),TEXT("voice")};float Values[]={MusicVolume,SFXVolume,VoiceVolume};
    for(int I=0;I<3;++I) {float Y=174+I*65.f;T(Names[I],270,Y+10,21,Ivory);Button(FString(TEXT("mix_"))+Ids[I]+TEXT("-"),TEXT("-"),650,Y,58,42);Center(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Values[I]*100)),772,Y+10,20,Gold);Button(FString(TEXT("mix_"))+Ids[I]+TEXT("+"),TEXT("+"),840,Y,58,42);}
    Button(TEXT("motion"),ReducedMotion?TEXT("Reduced motion: On"):TEXT("Reduced motion: Off"),270,383,330,42);
    Button(TEXT("subtitles"),Subtitles?TEXT("Subtitles: On"):TEXT("Subtitles: Off"),650,383,330,42);
    Button(TEXT("brightness"),FString::Printf(TEXT("Brightness: %.0f%%"),Brightness*100),270,440,330,42);
    Button(TEXT("window"),TEXT("1280 x 720 window"),270,497,215,42);
    Button(TEXT("fullscreen"),SupportsFullscreen(1920,1080)?TEXT("1080p fullscreen"):TEXT("1080p unavailable"),505,497,220,42,SupportsFullscreen(1920,1080));
    Button(TEXT("4k"),SupportsFullscreen(3840,2160)?TEXT("4K fullscreen"):TEXT("4K unavailable"),745,497,235,42,SupportsFullscreen(3840,2160));
    if(!SupportsFullscreen(3840,2160))T(TEXT("4K fullscreen requires a connected display supporting 3840 x 2160."),270,545,14,Muted);
    T(TEXT("WASD / arrows / left stick: move   E / A: interact   Tab: target"),270,565,16,Muted);
    Button(TEXT("back"),TEXT("Save & return"),270,603,710,42);
}
void AMaledictionHUD::DrawInventory()
{
    Buttons.Reset();
    const bool Armed=Flags.Contains(TEXT("weapon")),Ranged=Armed&&Flags.Contains(TEXT("ranged"));
    const bool HasSecondary=Flags.Contains(TEXT("armory_chest"));
    const FString Primary=U(WeaponName(Combat.Class));
    const FString Secondary=SelectedClass==0?TEXT("Gaoler's Bow"):SelectedClass==1?TEXT("Iron Crossbow"):TEXT("Ossuary Focus Grip");
    const FString Weapon=Armed?(Ranged?Secondary:Primary):TEXT("Bare hands");
    auto Fit=[this](const FString& Text,float X,float Y,float Width,float Size,FLinearColor Ink) {
        float W=0,H=0;
        for(;Size>14;Size-=1) {UFont* Font=FontFor(Size);GetTextSize(Text,W,H,Font,Size*1.3f/FMath::Max(1.f,Font->GetMaxCharHeight()));if(W<=Width)break;}
        T(Text,X,Y,Size,Ink);
    };
    auto Icon=[this,Armed](int Kind,float X,float Y,float Scale,FLinearColor Ink) {
        const bool Social=Kind==4||(Kind==0&&!Armed);
        const int Cell=Kind==4?3:Kind==0&&!Armed?15:Kind==0?SelectedClass:Kind==5?(SelectedClass==0?4:SelectedClass==1?3:2):Kind==1?5:Kind==2?6:7;
        const float Light=FMath::Max(.5f,FMath::Max(Ink.R,FMath::Max(Ink.G,Ink.B)));
        Art(Social?TEXT("social_marker_atlas"):TEXT("ui_items_vfx_atlas"),Cell,X+3*Scale,Y+3*Scale,46*Scale,46*Scale,FLinearColor(Light,Light,Light,Ink.A),0,true);
    };
    Panel(64,48,1152,624,true);
    Center(TEXT("INVENTORY"),640,76,35,Ivory);T(TEXT("ALL THINGS ENDURE"),941,86,13,Gold);T(TEXT("IN USEFUL HANDS"),967,106,12,Muted);
    Rule(92,128,1096,Gold*.6f);
    Panel(92,153,308,447,true);Panel(414,153,416,447,true);Panel(844,153,344,447,true);
    Center(TEXT("EQUIPMENT"),246,168,16,Gold);Center(TEXT("POSSESSIONS"),622,168,16,Gold);Center(TEXT("ITEM DETAILS"),1016,168,16,Gold);
    Fit(CharacterName,112,198,268,23,Ivory);
    T(U(ClassName(Combat.Class))+FString::Printf(TEXT("  /  Level %d"),Combat.Player.Level),112,226,16,Muted);
    R(108,254,276,232,FLinearColor(.007f,.010f,.014f,.75f));Frame(108,254,276,232);Disc(246,395,106,ClassColor()*.12f,true);
    Panel(111,265,49,57);Icon(Ranged?5:0,110,264,1,Gold);T(TEXT("HAND"),117,326,11,Muted);
    Panel(333,265,49,57);Icon(4,331,264,1,Gold);T(TEXT("ATTIRE"),335,326,11,Muted);
    Sprite(SelectedClass,0,246,483,225);
    Center(Weapon,246,491,17,Gold);
    Bar(TEXT("Health"),static_cast<float>(Combat.Player.Health),static_cast<float>(Combat.Player.MaxHealth),112,522,268,Crimson*1.1f);
    Bar(U(ResourceName(Combat.Class)),static_cast<float>(Combat.Player.Resource),static_cast<float>(Combat.Player.MaxResource),112,563,268,ClassColor());

    T(TEXT("EQUIPPED"),434,202,12,Gold);Fit(Weapon,434,224,373,22,Ivory);
    L(433,257,811,257,Gold*.3f);
    Button(TEXT("equip"),TEXT(""),432,273,380,57,HasSecondary);
    Icon(Ranged?0:5,438,276,.85f,HasSecondary?Gold:Muted);
    T(Ranged?TEXT("Equip primary weapon"):TEXT("Equip secondary weapon"),493,282,18,HasSecondary?Ivory:Muted);
    T(HasSecondary?(Ranged?Primary:Secondary):TEXT("Recover the armory cache"),493,307,15,Muted);
    Button(TEXT("heal"),TEXT(""),432,341,380,57,Combat.HealingDraughts>0&&Combat.Player.Health<Combat.Player.MaxHealth);
    Icon(1,438,344,.85f,Gold);T(TEXT("Healing Draught"),493,350,19,Ivory);T(FString::Printf(TEXT("Restore up to %d Health (45%%)"),HealingDraughtAmount(Combat.Player.MaxHealth)),493,375,15,Muted);
    T(FString::Printf(TEXT("x%d"),Combat.HealingDraughts),760,352,18,Gold);
    Button(TEXT("tonic"),TEXT(""),432,409,380,57,Combat.ResourceTonics>0&&Combat.Player.Resource<Combat.Player.MaxResource);
    Icon(2,438,412,.85f,Gold);T(TEXT("Resource Tonic"),493,418,19,Ivory);T(FString::Printf(TEXT("Restore up to %d "),ResourceTonicAmount())+U(ResourceName(Combat.Class)),493,443,15,Muted);
    T(FString::Printf(TEXT("x%d"),Combat.ResourceTonics),760,420,18,Gold);
    T(TEXT("KEY RING"),434,484,13,Gold);L(516,493,809,493,Gold*.3f);
    float KeyY=511;
    auto KeyRow=[this,&KeyY,&Icon](const FString& Name,const FString& State) {Icon(3,434,KeyY-5,.48f,Gold);T(Name,467,KeyY,17,Ivory);T(State,689,KeyY+2,13,Muted);KeyY+=25;};
    if(Flags.Contains(TEXT("cell_key")))KeyRow(TEXT("Rusk's Cell Key"),Flags.Contains(TEXT("cell_open"))?TEXT("Cell unlocked"):TEXT("Cell locked"));
    if(Flags.Contains(TEXT("service_key")))KeyRow(TEXT("Brass Service Key"),TEXT("Armory access"));
    if(Flags.Contains(TEXT("gallery_key")))KeyRow(TEXT("Surgeon's Key"),TEXT("Infirmary access"));
    if(KeyY==511)T(TEXT("No keys recovered"),434,517,17,Muted);

    FString DetailId=Buttons.IsValidIndex(Focus)?Buttons[Focus].Id:TEXT("equip");
    if(MouseNavigation) {
        float MouseX=0,MouseY=0;GetOwningPlayerController()->GetMousePosition(MouseX,MouseY);
        const FVector2D Pointer((MouseX-OX)/S,(MouseY-OY)/S);
        for(const FDemoButton& B:Buttons)if(Pointer.X>=B.Pos.X&&Pointer.X<=B.Pos.X+B.Size.X&&Pointer.Y>=B.Pos.Y&&Pointer.Y<=B.Pos.Y+B.Size.Y){DetailId=B.Id;break;}
    }
    const bool Heal=DetailId==TEXT("heal"),Tonic=DetailId==TEXT("tonic");
    const FString DetailName=Heal?TEXT("Healing Draught"):Tonic?TEXT("Resource Tonic"):HasSecondary?(Ranged?Primary:Secondary):Weapon;
    Fit(DetailName,865,203,302,25,Ivory);
    T(Heal||Tonic?TEXT("Consumable / carried supply"):HasSecondary?TEXT("Weapon / alternate grip"):Armed?TEXT("Weapon / equipped"):TEXT("Unarmed / confiscated gear"),865,235,15,Muted);
    L(865,264,1167,264,Gold*.35f);
    Icon(Heal?1:Tonic?2:HasSecondary&&!Ranged?5:0,940,277,2.8f,Gold);
    const FString Description=Heal?FString::Printf(TEXT("A bitter gaol remedy. Restores 45%% of maximum Health, up to %d. Consumed when used."),HealingDraughtAmount(Combat.Player.MaxHealth)):Tonic?FString::Printf(TEXT("A sealed restorative for your curse. Restores up to %d "),ResourceTonicAmount())+U(ResourceName(Combat.Class))+TEXT(" and is consumed when used."):!Armed?TEXT("Your weapons were confiscated. Fight with bare hands and innate class powers. Recovering a weapon improves your attacks."):!HasSecondary?TEXT("Recovered prison steel. The armory holds a ranged weapon. In combat, Attack lets you choose Normal or Ranged."):Ranged?TEXT("Your ranged weapon is equipped. Choose Normal or Ranged from Attack each turn; your class powers remain available."):TEXT("Equip your ranged weapon for exploration. In combat, choose Normal or Ranged from Attack each turn.");
    Wrap(Description,865,434,302,17,Muted);
    L(865,542,1167,542,Gold*.3f);
    FString Availability;
    if(Heal)Availability=Combat.HealingDraughts<=0?TEXT("No draughts remain"):Combat.Player.Health>=Combat.Player.MaxHealth?TEXT("Health is already full"):TEXT("Confirm to drink one draught");
    else if(Tonic)Availability=Combat.ResourceTonics<=0?TEXT("No tonics remain"):Combat.Player.Resource>=Combat.Player.MaxResource?U(ResourceName(Combat.Class))+TEXT(" is already full"):TEXT("Confirm to drink one tonic");
    else Availability=HasSecondary?TEXT("Confirm to change equipped grip"):TEXT("No alternate grip recovered");
    Wrap(Availability,865,555,302,16,Gold);
    T(TEXT("Up / Down: select   Enter / A: use"),94,625,16,Muted);
    Button(TEXT("resume"),TEXT("Return to the prison"),891,614,297,42);
}
void AMaledictionHUD::DrawJournal()
{
    Buttons.Reset();
    Panel(64,48,1152,624,true);Center(TEXT("THE PRISON JOURNAL"),640,76,34,Ivory);
    T(TEXT("WHAT THE GAOL KEEPS"),927,108,12,Gold);Rule(92,128,1096,Gold*.6f);
    Panel(92,153,498,181,true);T(TEXT("YOUR NEXT STEP"),113,172,15,Gold);
    Wrap(Objective(),113,205,454,25,Ivory);
    L(113,291,568,291,Gold*.3f);T(TEXT("CURRENT DISTRICT"),113,306,12,Muted);
    T(U(WorldRooms()[static_cast<size_t>(Area)].Name),274,303,17,Gold);

    Panel(92,352,498,239,true);T(TEXT("THE ROAD THROUGH BLACKTHORN"),113,372,16,Gold);
    const TCHAR* Districts[]={TEXT("I   Cellblock"),TEXT("II   Cold Passage"),TEXT("III   Candle Vigil"),TEXT("IV   Armory"),TEXT("V   Riot Gallery"),TEXT("VI   Infirmary")};
    for(int I=0;I<6;++I) {
        const float Y=407+I*27.f;const bool Current=I==Area;
        if(Current)R(109,Y-3,464,25,FLinearColor(.16f,.012f,.018f,.45f));
        Disc(121,Y+9,Current?3.8f:2.4f,Current?Ivory:I<Area?Gold:Muted*.5f);
        T(Districts[I],136,Y,18,Current?Ivory:I<Area?Gold:Muted);
        T(Current?TEXT("Here"):I<Area?TEXT("Behind you"):TEXT("Ahead"),453,Y+2,14,Current?Gold:Muted);
    }
    Panel(608,153,580,219,true);
    T(TEXT("THE WARDEN'S LEDGER"),630,174,18,Notes.Contains(TEXT("ledger"))?Gold:Muted);
    T(Notes.Contains(TEXT("ledger"))?TEXT("RECOVERED / CANDLE VIGIL"):TEXT("MISSING / CANDLE VIGIL"),630,207,12,Gold);
    L(630,234,1166,234,Gold*.3f);
    Wrap(Notes.Contains(TEXT("ledger"))?TEXT("Subject UNBOUND: pain response absent. Human memory persists. Transfer below the infirmary.\nIt is no mindless beast. Someone made it remember."):TEXT("The vigil's writing desk may hold answers. Search it when the passage is safe."),630,250,536,19,Muted);
    Panel(608,390,580,201,true);
    T(TEXT("THE SURGEON'S NOTE"),630,411,18,Notes.Contains(TEXT("surgeon"))?Gold:Muted);
    T(Notes.Contains(TEXT("surgeon"))?TEXT("RECOVERED / INFIRMARY"):TEXT("MISSING / INFIRMARY"),630,444,12,Gold);
    L(630,471,1166,471,Gold*.3f);
    Wrap(Notes.Contains(TEXT("surgeon"))?TEXT("It remembers the sun. It asks why we took its face."):TEXT("Beyond the riot, the infirmary records may reveal what the gaol made of its prisoners."),630,487,536,20,Muted);
    T(FString::Printf(TEXT("Level %d   /   Total XP %d   /   Threats resolved %d"),Combat.Player.Level,Combat.Player.XP,Cleared.Num()),94,613,17,Gold);
    T(FString::Printf(TEXT("%d XP until the next level. Growth continues beyond level 3."),Combat.XPToNextLevel()),94,641,15,Muted);
    Button(TEXT("resume"),TEXT("Return to the prison"),891,614,297,42);
}
void AMaledictionHUD::DrawEnding()
{
    PictureRegion(TEXT("story_boss_v1"),0,0,1280,720,.501f,.501f,.498f,.498f,FLinearColor::White*Brightness);
    Frame(14,14,1252,692);
    Panel(190,51,900,131,true);
    Center(TEXT("DAWN BEYOND THE GAOL"),640,73,39,Ivory);Rule(260,128,760,Gold);Center(TEXT("The curse follows. The prison does not."),640,147,21,Gold);
    Panel(240,470,800,143,true);Center(CharacterName+TEXT(" escaped Blackthorn Gaol."),640,496,24,Ivory);
    Center(FString::Printf(TEXT("Level %d   |   %d encounters cleared   |   The Unchained defeated"),Combat.Player.Level,Cleared.Num()),640,540,18,Gold);
    Center(TEXT("End of the first-area demo of Malediction"),640,574,17,Muted);
    Button(TEXT("new"),TEXT("Try another class"),320,639,300,48);Button(TEXT("main"),TEXT("Main menu"),660,639,300,48);
}
