#include "MaledictionGame.h"
#include "CombatAnimation.h"
#include "CombatStageLayout.h"
#include "AuthoredAnimation.h"
#include "CombatHeldPropLayout.h"
#include "CombatDialogue.h"
#include "AtlasLayout.h"
#include "MapArtLayout.h"
#include "WorldProjection.h"
#include "VisualTextureLayout.h"
#include "AppearanceModel.h"
#include "AppearanceLayout.h"
#include "AppearanceBodyLayout.h"
#include "WorldAnimation.h"
#include "WorldActorSpriteLayout.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialRenderProxy.h"
#include "MaterialShared.h"
#include "RenderingThread.h"
#include "Fonts/CompositeFont.h"
#include "TextureResource.h"
#include "PixelFormat.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Audio.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"
#include "ImageUtils.h"
#include "IImageWrapper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "UnrealEngine.h"
#include "Slate/SceneViewport.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include <algorithm>
using namespace Malediction;

static int SmokeExpectedTextureCount()
{
    unsigned Count=0;const AuthoredBank* Banks=AuthoredBanks(Count);TSet<FName> Names;
    for(unsigned I=0;I<Count;++I){
        Names.Add(FName(UTF8_TO_TCHAR(Banks[I].TextureName)));
        if(Banks[I].FurMaskTexture)Names.Add(FName(UTF8_TO_TCHAR(Banks[I].FurMaskTexture)));
        if(Banks[I].ClothMaskTexture)Names.Add(FName(UTF8_TO_TCHAR(Banks[I].ClothMaskTexture)));
    }
    for(int Chapter=0;Chapter<=7;++Chapter)for(const auto& Beat:StoryChapter(Chapter))Names.Add(FName(UTF8_TO_TCHAR(Beat.Texture)));
    // 30 base atlases, menu/chair/sconce/infirmary furniture, six map paintings,
    // six room combat backdrops plus lower ward and the actual stone projectile.
    return 48+Names.Num();
}

bool AMaledictionHUD::SmokeApproachProp(int RoomIndex,const char* Id)
{
    const auto& Room=WorldRooms()[static_cast<size_t>(RoomIndex)];
    for(const auto& P:Room.Props)if(P.Id==Id)
        for(float Radius:{.65f,.85f,1.1f,1.4f})
            for(const FVector2D D:{FVector2D(0,1),FVector2D(1,0),FVector2D(0,-1),FVector2D(-1,0)}) {
                const FVector2D At=FVector2D(P.X,P.Y)+D*Radius;
                if(!Walkable(At.X,At.Y)||!HasInteractionLine(Room,At.X,At.Y,P.X,P.Y,Flags.Contains(TEXT("cell_open"))))continue;
                bool Nearest=true;
                for(const auto& Other:Room.Props)
                    if(Other.Id!=P.Id&&Other.AtlasCell!=0&&!Other.Hint.empty()
                        &&FVector2D::Distance(At,FVector2D(Other.X,Other.Y))<Radius)Nearest=false;
                if(Nearest){Position=At;Camera=At;return true;}
            }
    return false;
}

TSharedPtr<FJsonObject> AMaledictionHUD::SmokeStationDrawReview(int Station,const FString& Screenshot)
{
    const TArray<FString> Required=Station==0?TArray<FString>{TEXT("vigil_barrel"),TEXT("sanctuary")}
        :Station==1?TArray<FString>{TEXT("armory_bolt_chest")}
        :Station==2?TArray<FString>{TEXT("medical_clean_tools")}
        :TArray<FString>{TEXT("vigil_pew_x_1"),TEXT("vigil_pew_y_1")};
    auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("screenshot"),Screenshot);
    Review->SetNumberField(TEXT("actualStationDraws"),WorldDressingDrawCount);Review->SetNumberField(TEXT("requiredStationDraws"),Required.Num());
    TArray<TSharedPtr<FJsonValue>> Bounds;
    for(const auto& Id:Required) {
        const FVector4* B=WorldDressingDrawBounds.Find(Id);
        const bool Visible=B&&B->X>=0&&B->Y>=76&&B->Z<=1280&&B->W<=646;
        SmokeCheck(Visible,FString(TEXT("Actual world furniture is drawn fully inside the unobscured play view: "))+Id);
        auto Entry=MakeShared<FJsonObject>();Entry->SetStringField(TEXT("id"),Id);Entry->SetBoolField(TEXT("submitted"),B!=nullptr);Entry->SetBoolField(TEXT("insidePlayView"),Visible);
        if(B){Entry->SetNumberField(TEXT("left"),B->X);Entry->SetNumberField(TEXT("top"),B->Y);Entry->SetNumberField(TEXT("right"),B->Z);Entry->SetNumberField(TEXT("bottom"),B->W);}
        Bounds.Add(MakeShared<FJsonValueObject>(Entry));
    }
    Review->SetArrayField(TEXT("requiredFurnitureBounds"),Bounds);return Review;
}

static FString SmokeScreenshotDirectory()
{
    FString Leaf;FParse::Value(FCommandLine::Get(),TEXT("MaledictionScreenshotDir="),Leaf);
    if(Leaf.IsEmpty()||Leaf.Contains(TEXT(".."))||Leaf.Contains(TEXT("/"))||Leaf.Contains(TEXT("\\"))||Leaf.Contains(TEXT(":")))Leaf=TEXT("Windows");
    return FPaths::ProjectSavedDir()/TEXT("Screenshots")/Leaf;
}

static TSharedPtr<FJsonObject> SmokeCombatWitnessJSON(const FCombatRenderWitness& W,bool PreviousFrame)
{
    auto Draw=MakeShared<FJsonObject>();
    Draw->SetBoolField(TEXT("previousRenderedFrame"),PreviousFrame);
    auto Dodge=MakeShared<FJsonObject>();
    Dodge->SetBoolField(TEXT("drawn"),W.ConcurrentDodge);Dodge->SetBoolField(TEXT("clear"),W.DodgeClear);Dodge->SetBoolField(TEXT("recovering"),W.DodgeRecovering);
    Dodge->SetBoolField(TEXT("measured"),W.DodgeMeasured);Dodge->SetBoolField(TEXT("zeroDeformation"),W.DodgeZeroDeformation);Dodge->SetBoolField(TEXT("retainedHead"),W.DodgeRetainedHead);
    Dodge->SetStringField(TEXT("bank"),W.DodgeBank);Dodge->SetStringField(TEXT("unavailable"),W.DodgeUnavailable);
    Dodge->SetNumberField(TEXT("token"),static_cast<double>(W.DodgeToken));Dodge->SetNumberField(TEXT("frame"),W.DodgeFrame);Dodge->SetNumberField(TEXT("head"),W.DodgeHead);
    Dodge->SetNumberField(TEXT("bodyTriangles"),W.DodgeBodyTriangles);Dodge->SetNumberField(TEXT("headTriangles"),W.DodgeHeadTriangles);Dodge->SetNumberField(TEXT("replaysSkipped"),W.DodgeReplaysSkipped);
    Dodge->SetNumberField(TEXT("progress"),W.DodgeProgress);Dodge->SetNumberField(TEXT("footX"),W.DodgeFootX);Dodge->SetNumberField(TEXT("footY"),W.DodgeFootY);Dodge->SetNumberField(TEXT("height"),W.DodgeHeight);
    Dodge->SetNumberField(TEXT("paintedTop"),W.DodgePaintedTop);Dodge->SetNumberField(TEXT("clearance"),W.DodgeClearance);Dodge->SetNumberField(TEXT("farLeft"),W.DodgeFarLeft);
    Dodge->SetNumberField(TEXT("projectileX"),W.ProjectileCenterX);Dodge->SetNumberField(TEXT("projectileY"),W.ProjectileCenterY);
    Dodge->SetNumberField(TEXT("projectileRadiusX"),W.ProjectileRadiusX);Dodge->SetNumberField(TEXT("projectileRadiusY"),W.ProjectileRadiusY);Dodge->SetNumberField(TEXT("flight"),W.ProjectileFlight);
    Draw->SetObjectField(TEXT("concurrentDodge"),Dodge);
    Draw->SetStringField(TEXT("type"),UTF8_TO_TCHAR(AnimationName(W.Type)));
    Draw->SetNumberField(TEXT("actor"),W.Actor);Draw->SetNumberField(TEXT("target"),W.Target);Draw->SetNumberField(TEXT("presentedActor"),W.PresentedActor);
    Draw->SetNumberField(TEXT("eventIndex"),W.EventIndex);Draw->SetNumberField(TEXT("eventTime"),W.EventTime);
    Draw->SetNumberField(TEXT("progress"),W.Progress);Draw->SetStringField(TEXT("phase"),UTF8_TO_TCHAR(CombatPhaseName(W.Phase)));
    Draw->SetNumberField(TEXT("cell"),W.Cell);Draw->SetNumberField(TEXT("nextCell"),W.NextCell);
    Draw->SetNumberField(TEXT("sampledPoseBlend"),W.PoseBlend);Draw->SetNumberField(TEXT("travel"),W.Travel);
    Draw->SetNumberField(TEXT("triangles"),W.TriangleCount);Draw->SetNumberField(TEXT("handX"),W.HandX);Draw->SetNumberField(TEXT("handY"),W.HandY);
    Draw->SetNumberField(TEXT("headX"),W.HeadX);Draw->SetNumberField(TEXT("headY"),W.HeadY);
    Draw->SetNumberField(TEXT("bloodParticles"),W.BloodParticleCount);Draw->SetNumberField(TEXT("bloodStains"),W.BloodStainCount);Draw->SetNumberField(TEXT("historicalBloodStains"),W.HistoricalBloodStains);Draw->SetNumberField(TEXT("impactPulse"),W.ImpactPulse);
    Draw->SetBoolField(TEXT("paintedFist"),W.PaintedFist);Draw->SetNumberField(TEXT("paintedFistX"),W.PaintedFistX);Draw->SetNumberField(TEXT("paintedFistY"),W.PaintedFistY);
    Draw->SetNumberField(TEXT("fistTargetX"),W.FistTargetX);Draw->SetNumberField(TEXT("fistTargetY"),W.FistTargetY);
    Draw->SetBoolField(TEXT("bossArena"),W.BossArena);Draw->SetBoolField(TEXT("paintedContact"),W.PaintedContact);
    Draw->SetNumberField(TEXT("playerHeight"),W.PlayerHeight);Draw->SetNumberField(TEXT("ordinaryHeight"),W.OrdinaryHeight);Draw->SetNumberField(TEXT("bossHeight"),W.BossHeight);
    Draw->SetNumberField(TEXT("materialX"),W.MaterialX);Draw->SetNumberField(TEXT("materialY"),W.MaterialY);
    Draw->SetNumberField(TEXT("contactTargetX"),W.ContactTargetX);Draw->SetNumberField(TEXT("contactTargetY"),W.ContactTargetY);
    Draw->SetNumberField(TEXT("groundContactX"),W.GroundContactX);Draw->SetNumberField(TEXT("groundContactY"),W.GroundContactY);
    Draw->SetNumberField(TEXT("targetFootX"),W.TargetFootX);Draw->SetNumberField(TEXT("targetFootY"),W.TargetFootY);Draw->SetNumberField(TEXT("targetHeight"),W.TargetHeight);
    Draw->SetNumberField(TEXT("attackScale"),W.AttackScale);Draw->SetNumberField(TEXT("targetScale"),W.TargetScale);
    Draw->SetNumberField(TEXT("effectFromX"),W.EffectFromX);Draw->SetNumberField(TEXT("effectFromY"),W.EffectFromY);
    Draw->SetNumberField(TEXT("effectToX"),W.EffectToX);Draw->SetNumberField(TEXT("effectToY"),W.EffectToY);
    Draw->SetNumberField(TEXT("bloodOriginX"),W.BloodOriginX);Draw->SetNumberField(TEXT("bloodOriginY"),W.BloodOriginY);Draw->SetNumberField(TEXT("bloodGroundY"),W.BloodGroundY);
    Draw->SetBoolField(TEXT("heldItem"),W.HeldItem);Draw->SetBoolField(TEXT("heldPose"),W.HeldPose);
    Draw->SetNumberField(TEXT("heldKind"),W.HeldKind);Draw->SetNumberField(TEXT("heldCell"),W.HeldCell);Draw->SetNumberField(TEXT("heldTriangles"),W.HeldTriangles);Draw->SetStringField(TEXT("heldBodyAtlas"),W.HeldBodyAtlas);
    Draw->SetNumberField(TEXT("heldGripX"),W.HeldGripX);Draw->SetNumberField(TEXT("heldGripY"),W.HeldGripY);Draw->SetNumberField(TEXT("heldTipX"),W.HeldTipX);Draw->SetNumberField(TEXT("heldTipY"),W.HeldTipY);
    Draw->SetNumberField(TEXT("heldSupportX"),W.HeldSupportX);Draw->SetNumberField(TEXT("heldSupportY"),W.HeldSupportY);Draw->SetNumberField(TEXT("heldHandX"),W.HeldHandX);Draw->SetNumberField(TEXT("heldHandY"),W.HeldHandY);
    Draw->SetNumberField(TEXT("heldMouthX"),W.HeldMouthX);Draw->SetNumberField(TEXT("heldMouthY"),W.HeldMouthY);Draw->SetNumberField(TEXT("heldRaise"),W.HeldRaise);Draw->SetNumberField(TEXT("heldDraw"),W.HeldDraw);
    Draw->SetNumberField(TEXT("heldLaunchX"),W.HeldLaunchX);Draw->SetNumberField(TEXT("heldLaunchY"),W.HeldLaunchY);Draw->SetNumberField(TEXT("heldSupportHandX"),W.HeldSupportHandX);Draw->SetNumberField(TEXT("heldSupportHandY"),W.HeldSupportHandY);
    Draw->SetBoolField(TEXT("authored"),W.Authored);Draw->SetBoolField(TEXT("authoredZeroDeformation"),W.AuthoredZeroDeformation);Draw->SetBoolField(TEXT("authoredZeroBlend"),W.AuthoredZeroBlend);Draw->SetBoolField(TEXT("authoredRetainedHead"),W.AuthoredRetainedHead);
    Draw->SetBoolField(TEXT("authoredMirrored"),W.AuthoredMirrored);
    Draw->SetBoolField(TEXT("authoredDrink"),W.AuthoredDrink);Draw->SetBoolField(TEXT("authoredDrinkContact"),W.AuthoredDrinkContact);Draw->SetBoolField(TEXT("authoredDrinkLipVisible"),W.AuthoredDrinkLipVisible);
    Draw->SetBoolField(TEXT("authoredDrinkBottleVisible"),W.AuthoredDrinkBottleVisible);
    Draw->SetNumberField(TEXT("authoredDrinkMouthX"),W.AuthoredDrinkMouthX);Draw->SetNumberField(TEXT("authoredDrinkMouthY"),W.AuthoredDrinkMouthY);
    Draw->SetNumberField(TEXT("authoredDrinkGripX"),W.AuthoredDrinkGripX);Draw->SetNumberField(TEXT("authoredDrinkGripY"),W.AuthoredDrinkGripY);
    Draw->SetNumberField(TEXT("authoredDrinkLipX"),W.AuthoredDrinkLipX);Draw->SetNumberField(TEXT("authoredDrinkLipY"),W.AuthoredDrinkLipY);
    Draw->SetNumberField(TEXT("authoredDrinkBottleLeft"),W.AuthoredDrinkBottleLeft);Draw->SetNumberField(TEXT("authoredDrinkBottleTop"),W.AuthoredDrinkBottleTop);
    Draw->SetNumberField(TEXT("authoredDrinkBottleRight"),W.AuthoredDrinkBottleRight);Draw->SetNumberField(TEXT("authoredDrinkBottleBottom"),W.AuthoredDrinkBottleBottom);
    Draw->SetNumberField(TEXT("authoredDrinkHeadHeight"),W.AuthoredDrinkHeadHeight);
    Draw->SetStringField(TEXT("authoredTexture"),W.AuthoredTexture);Draw->SetStringField(TEXT("authoredBankName"),W.AuthoredBankName);Draw->SetNumberField(TEXT("authoredFrameIndex"),W.AuthoredFrameIndex);
    Draw->SetNumberField(TEXT("authoredBodyTriangles"),W.AuthoredBodyTriangles);Draw->SetNumberField(TEXT("authoredHeadTriangles"),W.AuthoredHeadTriangles);
    Draw->SetNumberField(TEXT("authoredSelectedStart"),W.AuthoredSelectedStart);Draw->SetNumberField(TEXT("authoredSelectedEnd"),W.AuthoredSelectedEnd);
    Draw->SetBoolField(TEXT("authoredWeaponContact"),W.AuthoredWeaponContact);Draw->SetNumberField(TEXT("authoredWeaponX"),W.AuthoredWeaponX);Draw->SetNumberField(TEXT("authoredWeaponY"),W.AuthoredWeaponY);
    Draw->SetNumberField(TEXT("authoredNeckX"),W.AuthoredNeckX);Draw->SetNumberField(TEXT("authoredNeckY"),W.AuthoredNeckY);
    Draw->SetNumberField(TEXT("authoredFootX"),W.AuthoredFootX);Draw->SetNumberField(TEXT("authoredFootY"),W.AuthoredFootY);Draw->SetNumberField(TEXT("authoredHeight"),W.AuthoredHeight);
    Draw->SetNumberField(TEXT("authoredHeadJointX"),W.AuthoredHeadJointX);Draw->SetNumberField(TEXT("authoredHeadJointY"),W.AuthoredHeadJointY);
    Draw->SetBoolField(TEXT("authoredMaterial"),W.AuthoredMaterial);Draw->SetBoolField(TEXT("authoredUntintedCalibration"),W.AuthoredUntintedCalibration);Draw->SetNumberField(TEXT("authoredHeadVariant"),W.AuthoredHeadVariant);Draw->SetNumberField(TEXT("authoredBankHeadVariant"),W.AuthoredBankHeadVariant);
    Draw->SetNumberField(TEXT("authoredTone"),W.AuthoredTone);Draw->SetNumberField(TEXT("authoredCloth"),W.AuthoredCloth);Draw->SetNumberField(TEXT("authoredCanvasOutputSRGB"),W.AuthoredCanvasOutputSRGB);
    auto Color=[](FLinearColor C){TArray<TSharedPtr<FJsonValue>> A;for(float V:{C.R,C.G,C.B})A.Add(MakeShared<FJsonValueNumber>(V));return A;};
    Draw->SetArrayField(TEXT("authoredSkinTint"),Color(W.AuthoredSkinTint));Draw->SetArrayField(TEXT("authoredClothTint"),Color(W.AuthoredClothTint));
    Draw->SetBoolField(TEXT("authoredHeadMaterial"),W.AuthoredHeadMaterial);Draw->SetBoolField(TEXT("authoredFurCanonical"),W.AuthoredFurCanonical);Draw->SetBoolField(TEXT("authoredHeadFurCanonical"),W.AuthoredHeadFurCanonical);
    Draw->SetArrayField(TEXT("authoredHeadSkinTint"),Color(W.AuthoredHeadSkinTint));Draw->SetArrayField(TEXT("authoredHeadClothTint"),Color(W.AuthoredHeadClothTint));Draw->SetArrayField(TEXT("authoredFurChroma"),Color(W.AuthoredFurChroma));
    Draw->SetNumberField(TEXT("authoredFurBrightness"),W.AuthoredFurBrightness);Draw->SetNumberField(TEXT("authoredFurSourceFamilyGain"),W.AuthoredFurSourceFamilyGain);Draw->SetNumberField(TEXT("authoredHeadFurSourceFamilyGain"),W.AuthoredHeadFurSourceFamilyGain);
    Draw->SetStringField(TEXT("authoredFurMaskTexture"),W.AuthoredFurMaskTexture);Draw->SetBoolField(TEXT("authoredFurMaskEnabled"),W.AuthoredFurMaskEnabled);
    Draw->SetStringField(TEXT("authoredClothMaskTexture"),W.AuthoredClothMaskTexture);Draw->SetBoolField(TEXT("authoredClothMaskEnabled"),W.AuthoredClothMaskEnabled);
    auto Tint=Color(W.AuthoredTint);Tint.Add(MakeShared<FJsonValueNumber>(W.AuthoredTint.A));Draw->SetArrayField(TEXT("authoredTint"),Tint);
    return Draw;
}
static TSharedPtr<FJsonObject> SmokeActorWitnessJSON(const FActorRenderWitness& W)
{
    auto Actor=MakeShared<FJsonObject>();Actor->SetStringField(TEXT("id"),W.Id);Actor->SetStringField(TEXT("state"),W.State);Actor->SetStringField(TEXT("sheet"),W.Sheet);
    Actor->SetBoolField(TEXT("player"),W.Player);Actor->SetBoolField(TEXT("visible"),W.Visible);Actor->SetBoolField(TEXT("textured"),W.Textured);Actor->SetBoolField(TEXT("moving"),W.Moving);Actor->SetNumberField(TEXT("kind"),W.Kind);
    Actor->SetNumberField(TEXT("cell"),W.Cell);Actor->SetNumberField(TEXT("triangles"),W.Triangles);Actor->SetNumberField(TEXT("speed"),W.Speed);
    Actor->SetNumberField(TEXT("worldX"),W.WorldX);Actor->SetNumberField(TEXT("worldY"),W.WorldY);Actor->SetNumberField(TEXT("screenX"),W.ScreenX);Actor->SetNumberField(TEXT("screenY"),W.ScreenY);
    Actor->SetBoolField(TEXT("authored"),W.Authored);Actor->SetBoolField(TEXT("measuredLandmarksAvailable"),W.MeasuredLandmarksAvailable);
    if(W.Authored) {
        Actor->SetStringField(TEXT("authoredBankName"),W.AuthoredBankName);
        Actor->SetBoolField(TEXT("authoredZeroDeformation"),W.AuthoredZeroDeformation);Actor->SetBoolField(TEXT("authoredZeroBlend"),W.AuthoredZeroBlend);Actor->SetBoolField(TEXT("authoredRetainedHead"),W.AuthoredRetainedHead);
        Actor->SetBoolField(TEXT("authoredMirrored"),W.AuthoredMirrored);
        Actor->SetBoolField(TEXT("authoredMaterial"),W.AuthoredMaterial);Actor->SetNumberField(TEXT("authoredHeadVariant"),W.AuthoredHeadVariant);Actor->SetNumberField(TEXT("authoredBankHeadVariant"),W.AuthoredBankHeadVariant);
        Actor->SetNumberField(TEXT("authoredTone"),W.AuthoredTone);Actor->SetNumberField(TEXT("authoredCloth"),W.AuthoredCloth);Actor->SetNumberField(TEXT("authoredCanvasOutputSRGB"),W.AuthoredCanvasOutputSRGB);
        auto Color=[](FLinearColor C,bool Alpha){TArray<TSharedPtr<FJsonValue>> A;for(float V:{C.R,C.G,C.B})A.Add(MakeShared<FJsonValueNumber>(V));if(Alpha)A.Add(MakeShared<FJsonValueNumber>(C.A));return A;};
        Actor->SetArrayField(TEXT("authoredTint"),Color(W.AuthoredTint,true));Actor->SetArrayField(TEXT("authoredSkinTint"),Color(W.AuthoredSkinTint,false));Actor->SetArrayField(TEXT("authoredClothTint"),Color(W.AuthoredClothTint,false));
        Actor->SetBoolField(TEXT("authoredHeadMaterial"),W.AuthoredHeadMaterial);Actor->SetBoolField(TEXT("authoredFurCanonical"),W.AuthoredFurCanonical);Actor->SetBoolField(TEXT("authoredHeadFurCanonical"),W.AuthoredHeadFurCanonical);
        Actor->SetArrayField(TEXT("authoredHeadSkinTint"),Color(W.AuthoredHeadSkinTint,false));Actor->SetArrayField(TEXT("authoredHeadClothTint"),Color(W.AuthoredHeadClothTint,false));Actor->SetArrayField(TEXT("authoredFurChroma"),Color(W.AuthoredFurChroma,false));
        Actor->SetNumberField(TEXT("authoredFurBrightness"),W.AuthoredFurBrightness);Actor->SetNumberField(TEXT("authoredFurSourceFamilyGain"),W.AuthoredFurSourceFamilyGain);Actor->SetNumberField(TEXT("authoredHeadFurSourceFamilyGain"),W.AuthoredHeadFurSourceFamilyGain);
        Actor->SetStringField(TEXT("authoredFurMaskTexture"),W.AuthoredFurMaskTexture);Actor->SetBoolField(TEXT("authoredFurMaskEnabled"),W.AuthoredFurMaskEnabled);
        Actor->SetStringField(TEXT("authoredClothMaskTexture"),W.AuthoredClothMaskTexture);Actor->SetBoolField(TEXT("authoredClothMaskEnabled"),W.AuthoredClothMaskEnabled);
        Actor->SetNumberField(TEXT("authoredBodyTriangles"),W.AuthoredBodyTriangles);Actor->SetNumberField(TEXT("authoredHeadTriangles"),W.AuthoredHeadTriangles);Actor->SetNumberField(TEXT("authoredHeight"),W.AuthoredHeight);
        Actor->SetNumberField(TEXT("authoredPurpose"),W.AuthoredPurpose);Actor->SetNumberField(TEXT("authoredDirection"),W.AuthoredDirection);Actor->SetNumberField(TEXT("authoredWorldAction"),W.AuthoredWorldAction);
        Actor->SetNumberField(TEXT("authoredProgress"),W.AuthoredProgress);Actor->SetNumberField(TEXT("authoredSelectedStart"),W.AuthoredSelectedStart);Actor->SetNumberField(TEXT("authoredSelectedEnd"),W.AuthoredSelectedEnd);
        Actor->SetNumberField(TEXT("authoredNeckX"),W.AuthoredNeckX);Actor->SetNumberField(TEXT("authoredNeckY"),W.AuthoredNeckY);Actor->SetNumberField(TEXT("authoredHeadJointX"),W.AuthoredHeadJointX);Actor->SetNumberField(TEXT("authoredHeadJointY"),W.AuthoredHeadJointY);
        return Actor;
    }
    const FVector2D Points[]={FVector2D(W.LeftFootX,W.LeftFootY),FVector2D(W.RightFootX,W.RightFootY),FVector2D(W.LeftKneeX,W.LeftKneeY),FVector2D(W.RightKneeX,W.RightKneeY),FVector2D(W.HandX,W.HandY),FVector2D(W.RearHandX,W.RearHandY),FVector2D(W.HeadX,W.HeadY)};
    const TCHAR* Names[]={TEXT("leftFoot"),TEXT("rightFoot"),TEXT("leftKnee"),TEXT("rightKnee"),TEXT("frontHand"),TEXT("rearHand"),TEXT("head")};
    auto Joints=MakeShared<FJsonObject>();for(int I=0;I<7;++I) {
        const FVector2D Point=Points[I]-FVector2D(W.ScreenX,W.ScreenY);TArray<TSharedPtr<FJsonValue>> XY;
        XY.Add(MakeShared<FJsonValueNumber>(Point.X));XY.Add(MakeShared<FJsonValueNumber>(Point.Y));Joints->SetArrayField(Names[I],XY);
    }
    Actor->SetObjectField(TEXT("relativeJoints"),Joints);return Actor;
}
void AMaledictionHUD::SmokeBeginCaptureBinding()
{
    SmokeEndCaptureBinding();SmokeQueuedCaptures=0;SmokeCapturedDraws=0;SmokeInvalidCaptures=0;
    // Temporal evidence must not spend longer compressing a PNG than the
    // attack's contact hold. The native screenshot delegate supplies the exact
    // opaque viewport pixels. Temporal frames avoid zlib latency; static
    // authored montages use normal lossless PNG compression before any hash
    // or report is written, since their fixed poses have no contact clock.
    SmokeScreenshotPixelsHandle=UGameViewportClient::OnScreenshotCaptured().AddWeakLambda(this,[this](int32 Width,int32 Height,const TArray<FColor>& Pixels) {
        if(!SmokePendingCapture.IsValid())return;
        const double Started=FPlatformTime::Seconds();
        const FImageView Image(Pixels.GetData(),Width,Height,EGammaSpace::sRGB);
        const auto Quality=(FParse::Param(FCommandLine::Get(),TEXT("MaledictionAuthoredPoseReview"))||FParse::Param(FCommandLine::Get(),TEXT("MaledictionSaveRepairReview"))||FParse::Param(FCommandLine::Get(),TEXT("MaledictionForecastReview")))
            ?EImageCompressionQuality::Default:EImageCompressionQuality::Uncompressed;
        const bool Saved=FImageUtils::SaveImageByExtension(*SmokePendingCaptureName,Image,
            static_cast<int32>(Quality));
        SmokeCaptureWriteMs=static_cast<float>((FPlatformTime::Seconds()-Started)*1000.);
        if(!Saved)SmokeCheck(false,TEXT("Lossless temporal screenshot pixels save successfully: ")+SmokePendingCaptureName);
    });
    // ProcessScreenShots broadcasts this after the PNG has been saved from the
    // current viewport draw. Unlike the tick-time witness, these values belong
    // to the same frame as the pixels. Keep the requested tick separately.
    SmokeScreenshotProcessedHandle=FScreenshotRequest::OnScreenshotRequestProcessed().AddWeakLambda(this,[this]() {
        if(!SmokePendingCapture.IsValid())return;
        const TSharedPtr<FJsonObject> Frame=SmokePendingCapture;const FString Filename=SmokePendingCaptureName;
        SmokePendingCapture.Reset();SmokePendingCaptureName.Empty();
        const uint64 RequestedFrame=static_cast<uint64>(Frame->GetObjectField(TEXT("requestedTick"))->GetNumberField(TEXT("engineFrame")));
        const bool SameDraw=LastHUDDrawFrame==GFrameCounter&&RequestedFrame==GFrameCounter;
        const bool Saved=IFileManager::Get().FileExists(*Filename);
        auto Capture=MakeShared<FJsonObject>();Capture->SetBoolField(TEXT("screenshotProcessed"),true);Capture->SetBoolField(TEXT("sameRequestedDraw"),SameDraw);Capture->SetBoolField(TEXT("pngExists"),Saved);
        Capture->SetStringField(TEXT("pngEncoding"),(FParse::Param(FCommandLine::Get(),TEXT("MaledictionAuthoredPoseReview"))||FParse::Param(FCommandLine::Get(),TEXT("MaledictionSaveRepairReview"))||FParse::Param(FCommandLine::Get(),TEXT("MaledictionForecastReview")))
            ?TEXT("default-compressed-lossless-native-RGBA"):TEXT("uncompressed-lossless-native-RGBA"));Capture->SetNumberField(TEXT("captureWriteMs"),SmokeCaptureWriteMs);
        Capture->SetStringField(TEXT("file"),Filename);Capture->SetNumberField(TEXT("engineFrame"),static_cast<double>(GFrameCounter));Capture->SetNumberField(TEXT("lastHUDDrawFrame"),static_cast<double>(LastHUDDrawFrame));
        Capture->SetNumberField(TEXT("gameTime"),SmokeTime);Capture->SetNumberField(TEXT("monotonicSeconds"),FPlatformTime::Seconds());Capture->SetNumberField(TEXT("screen"),static_cast<int>(Screen));
        Capture->SetNumberField(TEXT("displayHealth"),DisplayHP);Capture->SetNumberField(TEXT("displayResource"),DisplayResource);
        TArray<TSharedPtr<FJsonValue>> EnemyValues;for(float HP:EnemyDisplayHP)EnemyValues.Add(MakeShared<FJsonValueNumber>(HP));Capture->SetArrayField(TEXT("displayEnemyHealth"),EnemyValues);
        Capture->SetObjectField(TEXT("renderWitness"),SmokeCombatWitnessJSON(CombatRenderWitness,false));
        TArray<TSharedPtr<FJsonValue>> AuthoredPoses;for(const auto& W:AuthoredPoseDrawWitnesses)AuthoredPoses.Add(MakeShared<FJsonValueObject>(SmokeCombatWitnessJSON(W,false)));
        Capture->SetArrayField(TEXT("authoredPoseDraws"),AuthoredPoses);
        FString Focus;Frame->TryGetStringField(TEXT("captureActor"),Focus);TArray<TSharedPtr<FJsonValue>> Actors;
        for(const FActorRenderWitness& W:ActorRenderWitnesses)if(Focus==TEXT("intro_")||Focus==TEXT("combat_")||Focus==TEXT("npc_riot_gallery_")?W.Id.StartsWith(Focus):W.Id==Focus)Actors.Add(MakeShared<FJsonValueObject>(SmokeActorWitnessJSON(W)));
        Capture->SetArrayField(TEXT("actors"),Actors);Capture->SetNumberField(TEXT("texturedVisuals"),TexturedVisualCount);Capture->SetNumberField(TEXT("untexturedPrimitives"),UntexturedPrimitiveCount);
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionVanecliftReview"))) {
            if(Screen==EDemoScreen::Intro) {
                Capture->SetStringField(TEXT("storyTexture"),StoryRenderedTexture);
                Capture->SetNumberField(TEXT("storyPanel"),StoryRenderedPanel);
                Capture->SetNumberField(TEXT("storyTime"),StoryBeatTime);
                Capture->SetNumberField(TEXT("storyDuration"),StoryBeatDuration);
                Capture->SetBoolField(TEXT("storyVoiceStarted"),StoryVoiceStarted);
            }
            Capture->SetNumberField(TEXT("cameraX"),Camera.X);Capture->SetNumberField(TEXT("cameraY"),Camera.Y);
            TArray<TSharedPtr<FJsonValue>> Clashes;
            if(Area>=0&&Area<static_cast<int>(WorldRooms().size()))for(const auto& Person:WorldRooms()[static_cast<size_t>(Area)].People)if(!Person.OpponentId.empty()) {
                const auto State=WorldSkirmishState(WorldRooms()[static_cast<size_t>(Area)],Person);auto Row=MakeShared<FJsonObject>();
                Row->SetStringField(TEXT("id"),UTF8_TO_TCHAR(Person.Id.c_str()));Row->SetStringField(TEXT("opponent"),UTF8_TO_TCHAR(Person.OpponentId.c_str()));
                Row->SetBoolField(TEXT("valid"),State.Valid);Row->SetBoolField(TEXT("walking"),State.Walking);Row->SetBoolField(TEXT("attacking"),State.Attacking);
                Row->SetBoolField(TEXT("reacting"),State.Reacting);Row->SetBoolField(TEXT("defeated"),State.Defeated);Row->SetBoolField(TEXT("finished"),State.Finished);
                Row->SetNumberField(TEXT("clock"),WorldSkirmishTime(Person));Row->SetNumberField(TEXT("worldX"),State.WorldX);Row->SetNumberField(TEXT("worldY"),State.WorldY);
                Row->SetNumberField(TEXT("distance"),State.TravelDistance);Row->SetNumberField(TEXT("facing"),State.Facing);Row->SetNumberField(TEXT("health"),State.HealthFraction);
                Row->SetNumberField(TEXT("contact"),State.LastContactIndex);Row->SetNumberField(TEXT("attackElapsed"),State.AttackElapsed);Row->SetNumberField(TEXT("reactionElapsed"),State.ReactionElapsed);
                Row->SetNumberField(TEXT("attack"),static_cast<int>(State.Attack));Row->SetNumberField(TEXT("reaction"),static_cast<int>(State.Reaction));
                Row->SetStringField(TEXT("loser"),UTF8_TO_TCHAR(State.LoserId.c_str()));Row->SetBoolField(TEXT("cleared"),Cleared.Contains(UTF8_TO_TCHAR(Person.Id.c_str())));
                Clashes.Add(MakeShared<FJsonValueObject>(Row));
            }
            Capture->SetArrayField(TEXT("skirmishes"),Clashes);
            TArray<TSharedPtr<FJsonValue>> Dressing;
            for(const auto& Entry:WorldDressingDrawBounds) {
                auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),Entry.Key);
                Row->SetNumberField(TEXT("left"),Entry.Value.X);Row->SetNumberField(TEXT("top"),Entry.Value.Y);
                Row->SetNumberField(TEXT("right"),Entry.Value.Z);Row->SetNumberField(TEXT("bottom"),Entry.Value.W);Dressing.Add(MakeShared<FJsonValueObject>(Row));
            }
            Capture->SetArrayField(TEXT("furnitureBounds"),Dressing);
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionSaveRepairReview"))||FParse::Param(FCommandLine::Get(),TEXT("MaledictionForecastReview"))){
            Capture->SetStringField(TEXT("saveFailureNotice"),SaveFailureNotice);Capture->SetStringField(TEXT("toast"),Toast);
            TArray<TSharedPtr<FJsonValue>> Controls;for(const auto& B:Buttons){auto Control=MakeShared<FJsonObject>();Control->SetStringField(TEXT("id"),B.Id);Control->SetBoolField(TEXT("enabled"),B.Enabled);Control->SetNumberField(TEXT("x"),B.Pos.X);Control->SetNumberField(TEXT("y"),B.Pos.Y);Control->SetNumberField(TEXT("width"),B.Size.X);Control->SetNumberField(TEXT("height"),B.Size.Y);Controls.Add(MakeShared<FJsonValueObject>(Control));}Capture->SetArrayField(TEXT("controls"),Controls);
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionForecastReview")))Capture->SetObjectField(TEXT("forecast"),SmokeForecastDrawJSON());
        Frame->SetObjectField(TEXT("capturedDraw"),Capture);++SmokeCapturedDraws;
        if(!SameDraw||!Saved) {++SmokeInvalidCaptures;SmokeCheck(false,TEXT("Screenshot callback is bound to its requested actual HUD draw and saved PNG: ")+Filename);}
    });
}
void AMaledictionHUD::SmokeQueueCapture(const FString& Filename,const TSharedPtr<FJsonObject>& Frame)
{
    if(SmokePendingCapture.IsValid()||!SmokeScreenshotProcessedHandle.IsValid()) {++SmokeInvalidCaptures;SmokeCheck(false,TEXT("Only one pending screenshot has an active captured-draw binding"));return;}
    auto Requested=MakeShared<FJsonObject>();Requested->Values=Frame->Values;
    Requested->SetNumberField(TEXT("engineFrame"),static_cast<double>(GFrameCounter));Requested->SetNumberField(TEXT("gameTime"),SmokeTime);
    Frame->SetObjectField(TEXT("requestedTick"),Requested);Frame->SetStringField(TEXT("metadataScope"),TEXT("requestedTick retains request-time values; capturedDraw binds the exact saved PNG after the current HUD draw"));
    SmokePendingCapture=Frame;SmokePendingCaptureName=Filename;++SmokeQueuedCaptures;
    FScreenshotRequest::RequestScreenshot(Filename,false,false);
}
void AMaledictionHUD::SmokeEndCaptureBinding()
{
    if(SmokeScreenshotPixelsHandle.IsValid()) {UGameViewportClient::OnScreenshotCaptured().Remove(SmokeScreenshotPixelsHandle);SmokeScreenshotPixelsHandle.Reset();}
    if(SmokeScreenshotProcessedHandle.IsValid()) {FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SmokeScreenshotProcessedHandle);SmokeScreenshotProcessedHandle.Reset();}
    SmokePendingCapture.Reset();SmokePendingCaptureName.Empty();
}

static ActionId ChooseSmokeAction(const CombatModel& M)
{
    for(const Fighter& E:M.Enemies)if(E.Health>0&&(E.HeavyTelegraphed||E.SlamTelegraphed)&&!(E.Health*100<=E.MaxHealth*35&&!E.Enraged))return ActionId::Defend;
    if(M.Player.Health<M.Player.MaxHealth*38/100&&M.CanUse(ActionId::HealingDraught))return ActionId::HealingDraught;
    if(M.Class==ClassId::Vampire) {if(M.Player.Health<M.Player.MaxHealth*75/100&&M.CanUse(ActionId::LifeSiphon))return ActionId::LifeSiphon;if(M.CanUse(ActionId::BloodProjectile))return ActionId::BloodProjectile;return ActionId::Bite;}
    if(M.Class==ClassId::Werewolf) {if(M.CanUse(ActionId::RendingCleave))return ActionId::RendingCleave;if(M.CanUse(ActionId::SavageBite)&&M.Enemies[static_cast<size_t>(M.FirstLivingEnemy())].BleedTurns==0)return ActionId::SavageBite;return ActionId::Scratch;}
    if(M.Player.Health<M.Player.MaxHealth*75/100&&M.CanUse(ActionId::GraveDrain))return ActionId::GraveDrain;
    if(M.CanUse(ActionId::NightsVerdict))return ActionId::NightsVerdict;
    if(M.CanUse(ActionId::SoulBolt))return ActionId::SoulBolt;return ActionId::StaffStrike;
}
void AMaledictionHUD::SmokeCheck(bool Result,const FString& Description)
{
    ++SmokeChecks;if(!Result) {SmokeErrors.Add(Description);UE_LOG(LogTemp,Error,TEXT("MALEDICTION SMOKE: %s"),*Description);}
    else UE_LOG(LogTemp,Display,TEXT("MALEDICTION SMOKE PASS: %s"),*Description);
}
TSharedPtr<FJsonObject> AMaledictionHUD::SmokeCheckAppearanceDraw(const FString& Group,int Choice)
{
    const auto* Complete=FindCompletePlayerBody(static_cast<ClassId>(SelectedClass),Head,true);
    const auto& AW=LastAuthoredDrawWitness;
    const bool CompleteDraw=Complete&&LastAuthoredDrawFrame==LastHUDDrawFrame&&AW.Authored&&AW.AuthoredZeroDeformation&&AW.AuthoredZeroBlend
        &&AW.AuthoredTexture==UTF8_TO_TCHAR(Complete->TextureName)&&AW.AuthoredBankName==UTF8_TO_TCHAR(AuthoredBankKey(*Complete))
        &&AW.AuthoredFrameIndex==0&&AW.AuthoredHeadVariant==Head&&AW.AuthoredBankHeadVariant==Head&&AW.AuthoredRetainedHead&&AW.AuthoredHeadTriangles==0
        &&AW.AuthoredBodyTriangles==2*static_cast<int>(AuthoredSourcePatchCount(Complete->Frames[0]));
    const bool HeadDraw=Complete?CompleteDraw:AppearanceHeadDrawCount>0&&LastAppearanceHeadTriangles>0&&LastAppearanceVariant==Head
        &&LastAppearanceView>=0&&LastAppearanceView<4;
    SmokeCheck(HeadDraw,FString::Printf(TEXT("Class %d %s option %d draws the exact approved connected identity"),SelectedClass,*Group,Choice));
    const auto Skin=AppearanceToneColor(static_cast<ClassId>(SelectedClass),Complexion);
    const auto Cloth=AppearanceClothColor(static_cast<ClassId>(SelectedClass),Accent);
    const FString Prefix=FString::Printf(TEXT("body_%s_"),SelectedClass==0?TEXT("vampire_unarmed_atlas"):SelectedClass==1?TEXT("werewolf_unarmed_atlas"):TEXT("necromancer_unarmed_atlas"));
    const FString Suffix=FString::Printf(TEXT("_%d_%d_0"),Complexion,Accent);bool ActualTints=false;
    for(const auto& Entry:AppearanceMaterials)if(Entry.Value&&Entry.Key.ToString().StartsWith(Prefix)&&Entry.Key.ToString().EndsWith(Suffix)) {
        const FLinearColor ActualSkin=Entry.Value->K2_GetVectorParameterValue(TEXT("SkinTint"));
        const FLinearColor ActualCloth=Entry.Value->K2_GetVectorParameterValue(TEXT("ClothTint"));
        ActualTints|=ActualSkin.Equals(FLinearColor(Skin.R,Skin.G,Skin.B,1),.001f)
            &&ActualCloth.Equals(FLinearColor(Cloth.R,Cloth.G,Cloth.B,1),.001f);
    }
    if(Complete)ActualTints=CompleteDraw&&AW.AuthoredMaterial&&AW.AuthoredCanvasOutputSRGB==1&&AW.AuthoredTone==Complexion&&AW.AuthoredCloth==Accent
        &&AW.AuthoredSkinTint.Equals(FLinearColor(Skin.R,Skin.G,Skin.B,1),.001f)&&AW.AuthoredClothTint.Equals(FLinearColor(Cloth.R,Cloth.G,Cloth.B,1),.001f);
    SmokeCheck(AppearanceMaterialDrawCount>0&&ActualTints,
        FString::Printf(TEXT("Class %d %s option %d uses the actual body material with approved independent skin and cloth tints"),SelectedClass,*Group,Choice));
    auto Review=MakeShared<FJsonObject>();Review->SetNumberField(TEXT("class"),SelectedClass);Review->SetStringField(TEXT("group"),Group);
    Review->SetNumberField(TEXT("choice"),Choice);Review->SetNumberField(TEXT("head"),Head);Review->SetNumberField(TEXT("tone"),Complexion);Review->SetNumberField(TEXT("cloth"),Accent);
    Review->SetNumberField(TEXT("headDraws"),AppearanceHeadDrawCount);Review->SetNumberField(TEXT("materialDraws"),AppearanceMaterialDrawCount);
    Review->SetNumberField(TEXT("headTriangles"),LastAppearanceHeadTriangles);Review->SetNumberField(TEXT("renderedVariant"),LastAppearanceVariant);Review->SetNumberField(TEXT("renderedView"),LastAppearanceView);
    Review->SetBoolField(TEXT("headMeshValid"),HeadDraw);Review->SetBoolField(TEXT("materialTintsValid"),ActualTints);
    Review->SetBoolField(TEXT("completeBody"),CompleteDraw);if(CompleteDraw){Review->SetStringField(TEXT("bankName"),AW.AuthoredBankName);Review->SetNumberField(TEXT("bodyTriangles"),AW.AuthoredBodyTriangles);Review->SetNumberField(TEXT("renderedVariant"),AW.AuthoredHeadVariant);Review->SetNumberField(TEXT("renderedView"),static_cast<int>(Complete->Frames[0].Appearance.View));}
    return Review;
}

void AMaledictionHUD::SmokeAppearanceTick()
{
    static FIntPoint RequestedResolution;
    UGameViewportClient* ViewportClient=GetWorld()->GetGameViewport();
    FSceneViewport* Viewport=ViewportClient?ViewportClient->GetGameViewport():nullptr;
    static FString Directory;
    static TArray<TSharedPtr<FJsonValue>> Montages;
    static int ActualPoseDraws=0,SettledDrawFrames=0;
    static bool ReadinessLogged=false;
    if(SmokeStage==0&&SmokeTime>1.5f) {
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty())Tag=TEXT("native-appearance");
        for(TCHAR Character:Tag)if(!FChar::IsAlnum(Character)&&Character!=TEXT('-')&&Character!=TEXT('_')) {Tag=TEXT("native-appearance");break;}
        Directory=FPaths::ProjectSavedDir()/TEXT("AppearancePoseReview")/Tag;IFileManager::Get().MakeDirectory(*Directory,true);
        RequestedResolution=Viewport?Viewport->GetSizeXY():FIntPoint::ZeroValue;
        SmokeCheck(Textures.Num()==SmokeExpectedTextureCount(),TEXT("Appearance pose review has all fixed and registered authored texture assets"));
        UMaterial* Material=AppearanceMaterial?AppearanceMaterial->GetMaterial():nullptr;
        const FMaterialResource* Resource=Material?Material->GetMaterialResource(GMaxRHIShaderPlatform):nullptr;
        SmokeCheck(Resource&&Resource->GetGameThreadShaderMap(),TEXT("Appearance pose review uses a compiled resident material shader"));
        for(int C=0;C<3;++C) {
            UTexture2D* HeadTexture=Textures.FindRef(FName(UTF8_TO_TCHAR(AppearanceHeadAtlas(static_cast<ClassId>(C)))));
            SmokeCheck(HeadTexture&&HeadTexture->GetResource()&&HeadTexture->GetResource()->TextureRHI.IsValid()&&HeadTexture->IsFullyStreamedIn(),
                FString::Printf(TEXT("Class %d approved head texture is resident for all pose joins"),C));
        }
        SmokeAppearancePoseReview=0;SmokeStage=1;SmokeTime=0;SettledDrawFrames=0;
    }else if(SmokeStage==1&&SmokeTime>.3f) {
        // First-use shader/pipeline work can stall one game frame for
        // seconds. Wall time alone does not establish that the newly
        // created MID resources have reached the rendering thread.
        UMaterial* Material=AppearanceMaterial?AppearanceMaterial->GetMaterial():nullptr;
        const FMaterialResource* Resource=Material?Material->GetMaterialResource(GMaxRHIShaderPlatform):nullptr;
        const FMaterialShaderMap* ShaderMap=Resource?Resource->GetGameThreadShaderMap():nullptr;
        // Canvas deliberately accepts incomplete shader maps (see
        // FMaterialRenderProxy::GetIncompleteMaterialWithFallback). Its
        // full-permutation completion flags can remain false after the
        // UI shaders are usable. Check the actual MID rendering resource.
        // Cooked game builds do not contain the editor shader compiler.
        // The runtime gate below still verifies the actual Canvas proxy
        // shader maps, twelve rendered frames and captured visible pixels.
        bool CompilationReady=true;
#if WITH_EDITOR
        CompilationReady=Resource&&Resource->IsCompilationFinished();
#endif
        bool MaterialsReady=Resource&&ShaderMap&&CompilationReady&&AppearanceMaterials.Num()>0;
        for(const auto& Entry:AppearanceMaterials)MaterialsReady&=Entry.Value&&Entry.Value->IsComplete();
        TArray<const FMaterialRenderProxy*> Proxies;
        for(const auto& Entry:AppearanceMaterials)if(Entry.Value)Proxies.Add(Entry.Value->GetRenderProxy());
        bool RenderResourcesReady=!Proxies.IsEmpty();
        const auto FeatureLevel=GMaxRHIFeatureLevel;
        ENQUEUE_RENDER_COMMAND(MaledictionAppearanceReadiness)([Proxies=MoveTemp(Proxies),FeatureLevel,&RenderResourcesReady](FRHICommandListImmediate&) {
            for(const FMaterialRenderProxy* Proxy:Proxies) {
                const FMaterial* RenderMaterial=Proxy?Proxy->GetMaterialNoFallback(FeatureLevel):nullptr;
                RenderResourcesReady&=RenderMaterial&&RenderMaterial->GetRenderingThreadShaderMap();
            }
        });
        FlushRenderingCommands();
        MaterialsReady&=RenderResourcesReady;
        if(!ReadinessLogged&&SmokeTime>2) {
            int CompleteInstances=0;for(const auto& Entry:AppearanceMaterials)CompleteInstances+=Entry.Value&&Entry.Value->IsComplete();
            UE_LOG(LogTemp,Display,TEXT("APPEARANCE READINESS resource=%d shaderMap=%d complete=%d finalized=%d compilationFinished=%d instances=%d completeInstances=%d actors=%d frames=%d"),
                Resource!=nullptr,ShaderMap!=nullptr,Resource&&Resource->IsGameThreadShaderMapComplete(),ShaderMap&&ShaderMap->IsCompilationFinalized(),
                CompilationReady,AppearanceMaterials.Num(),CompleteInstances,ActorRenderWitnesses.Num(),SettledDrawFrames);
            ReadinessLogged=true;
        }
        if(MaterialsReady&&ActorRenderWitnesses.Num()==16)++SettledDrawFrames;else SettledDrawFrames=0;
        if(SettledDrawFrames<12&&SmokeTime<15)return;
        SmokeCheck(MaterialsReady&&SettledDrawFrames>=12,TEXT("Appearance montage waits for usable Canvas MID resources and twelve actual rendered frames"));
        FlushRenderingCommands();
        const int Index=SmokeAppearancePoseReview,C=Index/8,Variant=Index%4;const bool Unarmed=(Index/4)%2!=0;
        const FString Stem=C==0?TEXT("vampire"):C==1?TEXT("werewolf"):TEXT("necromancer");
        const FString Sheet=Stem+(Unarmed?TEXT("_unarmed_atlas"):TEXT("_atlas"));
        const FString Filename=FString::Printf(TEXT("%02d-%s-%s-head%d.png"),Index+1,*Stem,Unarmed?TEXT("unarmed"):TEXT("armed"),Variant);
        const auto* Complete=FindCompletePlayerBody(static_cast<ClassId>(C),Variant,Unarmed);
        SmokeCheck(ActorRenderWitnesses.Num()==16&&(Complete?AppearanceHeadDrawCount==0&&AppearanceMaterialDrawCount>=16:AppearanceHeadDrawCount==16&&AppearanceMaterialDrawCount>=32),
            FString::Printf(TEXT("Montage %d actually draws sixteen approved complete character poses and body materials"),Index));
        SmokeCheck(UntexturedPrimitiveCount==0&&TexturedVisualCount>0,TEXT("Appearance pose montage uses only actual texture artwork"));
        TArray<TSharedPtr<FJsonValue>> Poses;
        for(const auto& W:ActorRenderWitnesses) {
            const auto* Body=FindAppearanceBodyFrame(TCHAR_TO_UTF8(*Sheet),W.Cell);
            const bool InRange=W.Cell>=0&&W.Cell<16;
            const bool CompleteValid=Complete&&InRange&&W.Authored&&W.AuthoredRetainedHead&&W.AuthoredZeroDeformation&&W.AuthoredZeroBlend
                &&W.Sheet==UTF8_TO_TCHAR(Complete->TextureName)&&W.AuthoredBankName==UTF8_TO_TCHAR(AuthoredBankKey(*Complete))
                &&W.AuthoredHeadVariant==Variant&&W.AuthoredBankHeadVariant==Variant&&W.AuthoredHeadTriangles==0
                &&W.AuthoredBodyTriangles==2*static_cast<int>(AuthoredSourcePatchCount(Complete->Frames[W.Cell]))&&W.AuthoredMaterial;
            const bool Valid=W.Player&&W.Visible&&W.Textured&&InRange&&(Complete?CompleteValid:W.Sheet==Sheet&&W.Triangles>0&&FCString::Atoi(*W.State)==Variant
                &&Body&&W.Kind==static_cast<int>(Body->View));
            SmokeCheck(Valid,FString::Printf(TEXT("Montage %d pose %02d has the actual selected attached head and exact source pose"),Index,W.Cell));
            if(Valid)++ActualPoseDraws;
            auto Pose=MakeShared<FJsonObject>();Pose->SetNumberField(TEXT("cell"),W.Cell);Pose->SetNumberField(TEXT("variant"),Complete?W.AuthoredHeadVariant:FCString::Atoi(*W.State));
            Pose->SetNumberField(TEXT("view"),Complete&&InRange?static_cast<int>(Complete->Frames[W.Cell].Appearance.View):W.Kind);Pose->SetNumberField(TEXT("headTriangles"),Complete?W.AuthoredHeadTriangles:W.Triangles);Pose->SetBoolField(TEXT("actualMeshAndMaterial"),Valid);
            Pose->SetBoolField(TEXT("completeBody"),CompleteValid);Pose->SetNumberField(TEXT("bodyTriangles"),W.AuthoredBodyTriangles);Pose->SetStringField(TEXT("bankName"),W.AuthoredBankName);
            Poses.Add(MakeShared<FJsonValueObject>(Pose));
        }
        auto Montage=MakeShared<FJsonObject>();Montage->SetNumberField(TEXT("class"),C);Montage->SetBoolField(TEXT("unarmed"),Unarmed);
        Montage->SetNumberField(TEXT("head"),Variant);Montage->SetStringField(TEXT("sheet"),Sheet);Montage->SetStringField(TEXT("file"),Filename);
        Montage->SetNumberField(TEXT("settledDrawFrames"),SettledDrawFrames);Montage->SetBoolField(TEXT("materialsReady"),MaterialsReady);
        Montage->SetBoolField(TEXT("renderResourcesReady"),RenderResourcesReady);
        Montage->SetBoolField(TEXT("allShaderPermutationsComplete"),Resource&&Resource->IsGameThreadShaderMapComplete());
        Montage->SetNumberField(TEXT("headDraws"),AppearanceHeadDrawCount);Montage->SetNumberField(TEXT("materialDraws"),AppearanceMaterialDrawCount);Montage->SetArrayField(TEXT("poses"),Poses);
        Montages.Add(MakeShared<FJsonValueObject>(Montage));FScreenshotRequest::RequestScreenshot(Directory/Filename,false,false);
        SmokeStage=2;SmokeTime=0;
    }else if(SmokeStage==2&&SmokeTime>.15f) {
        ++SmokeAppearancePoseReview;SmokeTime=0;SettledDrawFrames=0;
        if(SmokeAppearancePoseReview<24)SmokeStage=1;
        else {SmokeAppearancePoseReview=-1;SmokeStage=3;}
    }else if(SmokeStage==3&&SmokeTime>.3f) {
        SmokeCheck(Montages.Num()==24&&ActualPoseDraws==384,TEXT("All twenty-four approved head and weapon-state montages cover 384 actual pose joins"));
        auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Result->SetNumberField(TEXT("checks"),SmokeChecks);
        Result->SetStringField(TEXT("reviewType"),TEXT("appearance-poses"));Result->SetStringField(TEXT("directory"),Directory);
        Result->SetNumberField(TEXT("renderWidth"),RequestedResolution.X);Result->SetNumberField(TEXT("renderHeight"),RequestedResolution.Y);
        Result->SetBoolField(TEXT("offscreen"),FSlateApplication::Get().IsRenderingOffScreen());Result->SetNumberField(TEXT("actualPoseDraws"),ActualPoseDraws);
        Result->SetArrayField(TEXT("montages"),Montages);Result->SetStringField(TEXT("scope"),TEXT("All three approved male classes, armed and unarmed, all four head variants, all sixteen actual RigAtlas body/head poses. Fixed tone zero and cloth zero; static native join/occlusion review, separate from temporal locomotion/combat evidence."));
        TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Result->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Result,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("Logs/Appearance-pose-review.json")));
        Smoke=false;FPlatformMisc::RequestExit(false);
    }
}

void AMaledictionHUD::SmokeTick(float Delta)
{
    SmokeTime+=Delta;
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionProximityReview"))) {SmokeProximityReviewTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionVanecliftReview"))) {SmokeVanecliftTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionRunReview"))) {SmokeRunTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionSaveRepairReview"))) {SmokeSaveRepairTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionForecastReview"))) {SmokeForecastReviewTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionPerformanceReview"))) {PerformanceTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionAuthoredPoseReview"))) {SmokeAuthoredTick();return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionAppearancePoseReview"))) {SmokeAppearanceTick();return;}
    static FIntPoint RequestedResolution;
    static FIntPoint Before4KResolution;
    static EWindowMode::Type Before4KMode;
    static TSet<FString> TourCleared;
    static FString HeldHover;
    static FVector2D WallPosition;
    static FVector2D MovementStart;
    static double MovementGaitStart=0,WallGaitDistance=0;
    static bool BoundaryHadLever=false;
    static FVector2D NativeHeldAnalog=FVector2D::ZeroVector;
    static float WallFootstepTimestamp=0;
    static int PeakEffects=0;
    static float PreviousUnfocusedVolume=0,PreviousAppVolume=1;
    static float RecordingStartedAt=0,NaturalOpeningStartedAt=0,NaturalKeyPickupAt=0,NaturalGateUnlockedAt=0;
    static double RecordingWallRequestedAt=0,RecordingWallReturnedAt=0,NaturalOpeningWallAt=0,NaturalKeyWallAt=0,NaturalGateWallAt=0;
    static TArray<int> SavedAppearance;
    static FString PreviousControlLayout;
    static TSet<FString> VerifiedControlLayouts;
    static TSet<int> VerifiedControlScreens;
    static TArray<TSharedPtr<FJsonValue>> ControlLayoutReviews;
    static TArray<TSharedPtr<FJsonValue>> AppearanceReviews;
    static TSet<FString> StationTourFlags;
    static TArray<TSharedPtr<FJsonValue>> StationRenderReviews;
    static std::vector<CombatGroundStain> FirstTurnBlood;
    static bool RetainedBloodDuringSecondAction=false;
    static TSharedPtr<FJsonObject> BloodHistoryReview;
    PeakEffects=FMath::Max(PeakEffects,Effects.Num());
    const bool RecordAudio=FParse::Param(FCommandLine::Get(),TEXT("MaledictionRecordAudio"));
    const FString AudioReviewDir=FPaths::ProjectSavedDir()/TEXT("AudioReview");
    const FString AudioReviewFile=AudioReviewDir/TEXT("Malediction-smoke-master.wav");
    UGameViewportClient* ViewportClient=GetWorld()->GetGameViewport();
    FSceneViewport* Viewport=ViewportClient?ViewportClient->GetGameViewport():nullptr;
    const FInputDeviceId Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto NativeKey=[&](FKey Key,bool Release=true,bool Repeat=false) {
        HeldHover.Empty();
        if(!Viewport) {SmokeCheck(false,TEXT("Native keyboard viewport exists"));return;}
        const FKeyEvent Event(Key,FModifierKeysState(),Device,Repeat,0,0);
        Viewport->OnKeyDown(Viewport->GetCachedGeometry(),Event);
        if(Release)Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);
    };
    auto ReleaseKey=[&](FKey Key) {
        if(Viewport)Viewport->OnKeyUp(Viewport->GetCachedGeometry(),FKeyEvent(Key,FModifierKeysState(),Device,false,0,0));
    };
    auto NativeAnalog=[&](FKey Key,float Value) {
        if(Key==EKeys::Gamepad_LeftX)NativeHeldAnalog.X=Value;
        else if(Key==EKeys::Gamepad_LeftY)NativeHeldAnalog.Y=Value;
    };
    // One owner submits one sample per axis after this tick's state changes.
    // This covers every early-return review branch and prevents held+neutral
    // values accumulating in the same input frame during fixture transitions.
    ON_SCOPE_EXIT {
        if(Viewport)for(const auto& Axis:{TPair<FKey,float>(EKeys::Gamepad_LeftX,static_cast<float>(NativeHeldAnalog.X)),TPair<FKey,float>(EKeys::Gamepad_LeftY,static_cast<float>(NativeHeldAnalog.Y))})
            Viewport->OnAnalogValueChanged(Viewport->GetCachedGeometry(),FAnalogInputEvent(Axis.Key,FModifierKeysState(),Device,false,0,0,Axis.Value));
    };
    auto NativeProcessedAnalog=[&](FKey Key,float Desired) {
        // The viewport receives raw stick input; GetInputAnalogKeyState reads
        // MassageAxisInput's processed value. Invert the configured mapping
        // when a geometry fixture needs an exact processed axis ratio.
        float Raw=Desired;FInputAxisProperties Props;
        const auto* Controller=GetOwningPlayerController();
        if(Desired!=0&&Controller&&Controller->PlayerInput&&Controller->PlayerInput->GetAxisProperties(Key,Props)) {
            if(Props.Sensitivity>SMALL_NUMBER&&Props.Exponent>SMALL_NUMBER) {
                const float Scaled=(Props.bInvert?-Desired:Desired)/Props.Sensitivity;
                const float Magnitude=FMath::Pow(FMath::Abs(Scaled),1.f/Props.Exponent);
                Raw=FMath::Sign(Scaled)*(Props.DeadZone+(1.f-Props.DeadZone)*Magnitude);
            }else SmokeCheck(false,TEXT("Exact-axis native fixture requires a positive configured stick sensitivity and exponent"));
        }
        NativeAnalog(Key,FMath::Clamp(Raw,-1.f,1.f));
    };
    auto ResolutionAccepted=[&](int X,int Y,EWindowMode::Type Mode) {
        // Engine SceneViewport::ResizeFrame intentionally preserves the fixed
        // target size in RenderOffscreen. Check its accepted system request;
        // independent launches verify actual 720p/1080p/4K render dimensions.
        const FIntPoint Actual=Viewport?Viewport->GetSizeXY():FIntPoint::ZeroValue;
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION DISPLAY CHECK: requested=%dx%d mode=%d system=%dx%d mode=%d viewport=%dx%d offscreen=%d"),
            X,Y,static_cast<int>(Mode),GSystemResolution.ResX,GSystemResolution.ResY,static_cast<int>(GSystemResolution.WindowMode),Actual.X,Actual.Y,FSlateApplication::Get().IsRenderingOffScreen());
        return GSystemResolution.ResX==X&&GSystemResolution.ResY==Y&&GSystemResolution.WindowMode==Mode
            &&(FSlateApplication::Get().IsRenderingOffScreen()||(Viewport&&Viewport->GetSizeXY()==FIntPoint(X,Y)));
    };
    auto NativeSelect=[&](const FString& Id,bool Confirm=true) {
        const int Index=Buttons.IndexOfByPredicate([&](const FDemoButton& B){return B.Id==Id;});
        if(Index==INDEX_NONE) {SmokeCheck(false,TEXT("Keyboard selectable control exists: ")+Id);return;}
        const int Steps=(Index-Focus+Buttons.Num())%Buttons.Num();
        for(int I=0;I<Steps;++I)NativeKey(EKeys::Down);
        if(Confirm)NativeKey(EKeys::Enter);
    };
    auto NativeClick=[&](const FString& Id,bool Press=true,bool Validate=true) {
        if(Press)HeldHover.Empty();else if(Validate)HeldHover=Id;
        const FDemoButton* Found=Buttons.FindByPredicate([&](const FDemoButton& B){return B.Id==Id;});
        if(!Viewport||!Found) {SmokeCheck(false,TEXT("Native clickable control exists: ")+Id);return;}
        // Use the rendered button bounds, then the viewport's actual geometry.
        // This exercises DPI conversion, capture policy, viewport routing,
        // controller dispatch and the HUD hit test rather than calling Click.
        const FVector2D Pixel(OX+(Found->Pos.X+Found->Size.X*.5)*S,OY+(Found->Pos.Y+Found->Size.Y*.5)*S);
        const FGeometry Geometry=Viewport->GetCachedGeometry();
        const FIntPoint Size=Viewport->GetSizeXY();
        const FVector2D Local(Pixel.X/Size.X*Geometry.GetLocalSize().X,Pixel.Y/Size.Y*Geometry.GetLocalSize().Y);
        const FVector2D Absolute=Geometry.LocalToAbsolute(Local);
        const TSet<FKey> None;
        // A native hover persists at the OS cursor position. A one-shot
        // injected event can be replaced by Slate's real cursor polling before
        // the next draw; use the viewport's documented cursor API onscreen.
        if(!Press&&!FSlateApplication::Get().IsRenderingOffScreen())Viewport->SetMouse(FMath::RoundToInt(Pixel.X),FMath::RoundToInt(Pixel.Y));
        Viewport->OnMouseMove(Geometry,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::Invalid,0,FModifierKeysState()));
        FVector2D Cached;
        if(Validate)SmokeCheck(ViewportClient->GetMousePosition(Cached)&&FVector2D::Distance(Pixel,Cached)<2,
            TEXT("Viewport mouse coordinates match rendered control: ")+Id);
        if(!Press)return;
        TSet<FKey> Down;Down.Add(EKeys::LeftMouseButton);
        Viewport->OnMouseButtonDown(Geometry,FPointerEvent(Device,0,Absolute,Absolute,Down,EKeys::LeftMouseButton,0,FModifierKeysState()));
        Viewport->OnMouseButtonUp(Geometry,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
    };
    auto BattleFixture=[&](bool AllowFlee=true) {
        Combat.SetClass(ClassId::Necromancer,TCHAR_TO_UTF8(*CharacterName));Combat.GrantXP(260);
        SelectedClass=2;Flags.Add(TEXT("weapon"));Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_open"));Area=2;
        const Malediction::Encounter* Authored=nullptr;
        for(const auto& E:WorldRooms()[2].Encounters)if(E.Id=="vigil_guard")Authored=&E;
        SmokeCheck(Authored!=nullptr,TEXT("Input fixture uses the actual authored homogeneous guard encounter"));
        if(!Authored)return;
        Cleared.Remove(UTF8_TO_TCHAR(Authored->Id.c_str()));Position=FVector2D(4.5,18.5);Camera=Position;
        Encounter(*Authored);ActiveTitle=TEXT("Authored guard input fixture");
        // No-escape is an explicitly synthetic rule fixture; its slot roster
        // remains the real homogeneous authored one and cannot bypass commit.
        if(!AllowFlee)Combat.BeginBattle(ActiveWorldEngagement.Kinds,false);
        Target=0;CombatMenu=0;AnimationIndex=-1;AnimationTime=0;
        DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);EnemyDisplayHP.Empty();
        for(const auto& Enemy:Combat.Enemies)EnemyDisplayHP.Add(static_cast<float>(Enemy.Health));
        SetScreen(EDemoScreen::Combat);
    };
    auto NativeProp=[&](int AreaIndex,const char* Id) {
        Area=AreaIndex;EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
        const bool Reachable=SmokeApproachProp(AreaIndex,Id);
        SmokeCheck(Reachable,FString(TEXT("Native interaction starts beside its object on clear walkable floor: "))+UTF8_TO_TCHAR(Id));
        if(Reachable)NativeKey(EKeys::E);
    };
    auto CellGateInside=[]() {
        for(const auto& Prop:WorldRooms()[0].Props)if(Prop.Id=="riot_gate")return FVector2D(Prop.X,Prop.Y-1.f);
        return FVector2D(9.5,10.5);
    };
    auto Shot=[this](const TCHAR* Name) {
        ScreenTime=FMath::Max(1.f,ScreenTime);
        const FString Dir=SmokeScreenshotDirectory();IFileManager::Get().MakeDirectory(*Dir,true);
        FScreenshotRequest::RequestScreenshot(Dir/FString(Name),false,false);
    };

    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionDisplayReview"))) {
        if(SmokeStage==0&&SmokeTime>.6f) {RequestedResolution=Viewport->GetSizeXY();NativeClick(TEXT("settings"));SmokeStage=1;}
        else if(SmokeStage==1&&SmokeTime>1) {NativeClick(TEXT("window"));SmokeStage=2;}
        else if(SmokeStage==2&&SmokeTime>3) {
            SmokeCheck(ResolutionAccepted(1280,720,EWindowMode::Windowed),TEXT("Native window mode resizes the actual viewport"));
            NativeClick(TEXT("fullscreen"));SmokeStage=3;
        }else if(SmokeStage==3&&SmokeTime>5) {
            SmokeCheck(SupportsFullscreen(1920,1080)?ResolutionAccepted(1920,1080,EWindowMode::Fullscreen)
                :(!Toast.IsEmpty()&&ResolutionAccepted(1280,720,EWindowMode::Windowed)),TEXT("Native 1080p mode matches the target display or explains its absence"));
            Before4KResolution=Viewport->GetSizeXY();Before4KMode=GSystemResolution.WindowMode;Toast.Empty();NativeClick(TEXT("4k"));SmokeStage=4;
        }else if(SmokeStage==4&&SmokeTime>7) {
            SmokeCheck(SupportsFullscreen(3840,2160)?ResolutionAccepted(3840,2160,EWindowMode::Fullscreen)
                :(!Toast.IsEmpty()&&ResolutionAccepted(Before4KResolution.X,Before4KResolution.Y,Before4KMode)),TEXT("Native 4K mode matches the target display or explains its absence"));
            GetOwningPlayerController()->ConsoleCommand(FString::Printf(TEXT("r.SetRes %dx%dw"),RequestedResolution.X,RequestedResolution.Y));SmokeStage=5;
        }else if(SmokeStage==5&&SmokeTime>9) {
            SmokeCheck(Viewport->GetSizeXY()==RequestedResolution,TEXT("Display controls restore the requested viewport and native hit-test coordinates"));
            auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Result->SetNumberField(TEXT("checks"),SmokeChecks);
            TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Result->SetArrayField(TEXT("errors"),Errors);
            FString Json;FJsonSerializer::Serialize(Result,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("Logs/Display-review.json")));
            Smoke=false;FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionWorldReview"))) {
        // Prepare viewpoints and hold ordinary viewport keys; animation and
        // world clocks advance only through the normal game Tick.
        struct FWorldCase {FString Id,Actor;int Class=0,Room=1,Person=-1,Direction=-1;bool Armed=false,Intro=false;};
        struct FWorldProbe {
            FVector2D Minimum[7],Maximum[7];
            TSet<int> Cells,DirectionalCells;TSet<FString> States,Sheets;
            TSet<FString> AuthoredFrames,AuthoredMovingFrames;
            int Samples=0,MovingSamples=0,Triangles=0,LegacySamples=0,AuthoredSamples=0,AuthoredMovingSamples=0;
            bool Textured=true,Visible=true,Finite=true,PositionSafe=true,DirectionalValid=true,AuthoredValid=true;
            FVector2D FirstWorld,LastWorld,MinimumWorld,MaximumWorld;
            FWorldProbe() {for(int I=0;I<7;++I){Minimum[I]=FVector2D(1e9,1e9);Maximum[I]=FVector2D(-1e9,-1e9);}}
            float Range(int I) const {return static_cast<float>((Maximum[I]-Minimum[I]).Size());}
        };
        static TArray<FWorldCase> Cases;
        static TArray<TSharedPtr<FJsonValue>> Reviews,Frames;
        static TMap<FString,FWorldProbe> Probes;
        static TSet<FString> ReviewedPeople,ReviewedIntro;
        static int CaseIndex=-1,Phase=0,FrameIndex=0,UntexturedFrames=0,EmptyTextureFrames=0;
        static float PhaseAt=0,CaseAt=0,NextCapture=0,RecordingAt=0,WorldPreviousUnfocused=0,WorldPreviousVolume=1;
        static FString ReviewRoot;
        static bool Patrol=false,HadPlayerInIntro=false;
        auto ReleaseMovement=[&]() {for(FKey K:{EKeys::W,EKeys::A,EKeys::S,EKeys::D})ReleaseKey(K);NativeAnalog(EKeys::Gamepad_LeftX,0);NativeAnalog(EKeys::Gamepad_LeftY,0);};
        auto ProbeJSON=[](const FString& Id,const FWorldProbe& P) {
            auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("id"),Id);Item->SetNumberField(TEXT("samples"),P.Samples);
            Item->SetNumberField(TEXT("movingSamples"),P.MovingSamples);Item->SetNumberField(TEXT("triangles"),P.Triangles);
            Item->SetNumberField(TEXT("legacyJointSamples"),P.LegacySamples);Item->SetNumberField(TEXT("authoredSamples"),P.AuthoredSamples);Item->SetNumberField(TEXT("authoredMovingSamples"),P.AuthoredMovingSamples);
            Item->SetBoolField(TEXT("authoredFramesValid"),P.AuthoredValid);Item->SetBoolField(TEXT("authoredUsesSyntheticJointProbes"),false);
            Item->SetBoolField(TEXT("textured"),P.Textured);Item->SetBoolField(TEXT("visible"),P.Visible);Item->SetBoolField(TEXT("finite"),P.Finite);
            const TCHAR* Names[]={TEXT("leftFoot"),TEXT("rightFoot"),TEXT("leftKnee"),TEXT("rightKnee"),TEXT("frontHand"),TEXT("rearHand"),TEXT("head")};
            if(P.LegacySamples) {auto Ranges=MakeShared<FJsonObject>();for(int I=0;I<7;++I)Ranges->SetNumberField(Names[I],P.Range(I));Item->SetObjectField(TEXT("legacyRelativeJointRangePixels"),Ranges);}
            TArray<TSharedPtr<FJsonValue>> AuthoredFrames;for(const auto& Frame:P.AuthoredFrames)AuthoredFrames.Add(MakeShared<FJsonValueString>(Frame));Item->SetArrayField(TEXT("authoredPaintedFrames"),AuthoredFrames);
            TArray<TSharedPtr<FJsonValue>> Cells,States;for(int Cell:P.Cells)Cells.Add(MakeShared<FJsonValueNumber>(Cell));for(const FString& State:P.States)States.Add(MakeShared<FJsonValueString>(State));
            Item->SetArrayField(TEXT("paintedCells"),Cells);Item->SetArrayField(TEXT("states"),States);
            TArray<TSharedPtr<FJsonValue>> DirectionalCells,Sheets;
            for(int Cell:P.DirectionalCells)DirectionalCells.Add(MakeShared<FJsonValueNumber>(Cell));for(const FString& Sheet:P.Sheets)Sheets.Add(MakeShared<FJsonValueString>(Sheet));
            Item->SetArrayField(TEXT("directionalPaintedCells"),DirectionalCells);Item->SetArrayField(TEXT("sheets"),Sheets);Item->SetBoolField(TEXT("directionalFramesValid"),P.DirectionalValid);
            Item->SetNumberField(TEXT("worldDisplacement"),FVector2D::Distance(P.FirstWorld,P.LastWorld));Item->SetNumberField(TEXT("worldPositionRange"),(P.MaximumWorld-P.MinimumWorld).Size());Item->SetBoolField(TEXT("positionSafe"),P.PositionSafe);return Item;
        };
        if(CaseIndex<0) {
            if(SmokeTime<1)return;
            const TCHAR* ClassNames[]={TEXT("vampire"),TEXT("werewolf"),TEXT("necromancer")};
            const TCHAR* Directions[]={TEXT("south"),TEXT("east"),TEXT("north"),TEXT("west")};
            for(int C=0;C<3;++C)for(int Armed=0;Armed<2;++Armed)for(int D=-1;D<4;++D) {
                FWorldCase Spec;Spec.Id=FString::Printf(TEXT("player-%s-%s-%s"),ClassNames[C],Armed?TEXT("armed"):TEXT("unarmed"),D<0?TEXT("idle"):Directions[D]);
                Spec.Actor=TEXT("player");Spec.Class=C;Spec.Armed=Armed!=0;Spec.Direction=D;Cases.Add(Spec);
            }
            for(int Rm=0;Rm<static_cast<int>(WorldRooms().size());++Rm)for(int P=0;P<static_cast<int>(WorldRooms()[static_cast<size_t>(Rm)].People.size());++P) {
                FWorldCase Spec;Spec.Actor=UTF8_TO_TCHAR(WorldRooms()[static_cast<size_t>(Rm)].People[static_cast<size_t>(P)].Id.c_str());
                Spec.Id=TEXT("npc-")+Spec.Actor;Spec.Room=Rm;Spec.Person=P;Cases.Add(Spec);
            }
            FWorldCase Intro;Intro.Id=TEXT("intro-natural-guards-and-unbound");Intro.Intro=true;Intro.Room=0;Cases.Add(Intro);
            FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
            if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\")))Tag=TEXT("World-Native");
            ReviewRoot=FPaths::ProjectSavedDir()/TEXT("AnimationReview")/Tag;IFileManager::Get().MakeDirectory(*ReviewRoot,true);
            SmokeBeginCaptureBinding();
            RequestedResolution=Viewport?Viewport->GetSizeXY():FIntPoint::ZeroValue;
            ReducedMotion=false;SmokeAtlasReview=-1;Brightness=1;MusicVolume=.70f;SFXVolume=.72f;VoiceVolume=1;RecordingAt=SmokeTime;
            if(RecordAudio) {WorldPreviousUnfocused=FApp::GetUnfocusedVolumeMultiplier();WorldPreviousVolume=FApp::GetVolumeMultiplier();FApp::SetUnfocusedVolumeMultiplier(1);FApp::SetVolumeMultiplier(1);UAudioMixerBlueprintLibrary::StartRecordingOutput(this,300);}
            CaseIndex=0;Phase=0;
        }
        if(CaseIndex>=Cases.Num()) {
            if(Phase!=9) {
                ReleaseMovement();
                if(RecordAudio)UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("Malediction-world-master"),ReviewRoot);
                Phase=9;PhaseAt=SmokeTime;return;
            }
            if(SmokeTime-PhaseAt<5)return;
            SmokeCheck(Cases.Num()==107&&ReviewedPeople.Num()==76,TEXT("Native world review covers all 76 persistent NPC identities and 30 player locomotion cases"));
            SmokeCheck(SmokeQueuedCaptures>0&&SmokeCapturedDraws==SmokeQueuedCaptures&&SmokeInvalidCaptures==0&&!SmokePendingCapture.IsValid(),TEXT("Every world PNG is bound to its exact processed HUD draw"));
            SmokeCheck(ReviewedIntro.Num()==4&&!HadPlayerInIntro,TEXT("Natural intro renders all four scripted actors and no player character"));
            if(RecordAudio) {
                TArray<uint8> Bytes;FWaveModInfo Wave;int Peak=0;int64 Count=0,Clipped=0;
                const bool Valid=FFileHelper::LoadFileToArray(Bytes,*(ReviewRoot/TEXT("Malediction-world-master.wav")))&&Wave.ReadWaveInfo(Bytes.GetData(),Bytes.Num())&&Wave.pBitsPerSample&&*Wave.pBitsPerSample==16;
                if(Valid)for(uint32 I=0;I+1<Wave.SampleDataSize;I+=2){int16 Sample;FMemory::Memcpy(&Sample,Wave.SampleDataStart+I,sizeof(Sample));Peak=FMath::Max(Peak,FMath::Abs(static_cast<int>(Sample)));++Count;if(Sample==MIN_int16||Sample==MAX_int16)++Clipped;}
                SmokeCheck(Valid&&Count>0&&Peak>32,TEXT("Native world master contains non-silent PCM"));SmokeCheck(Valid&&Count>0&&Clipped==0,TEXT("Native world master contains no clipped PCM samples"));
                FApp::SetUnfocusedVolumeMultiplier(WorldPreviousUnfocused);FApp::SetVolumeMultiplier(WorldPreviousVolume);
            }
            auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Result->SetNumberField(TEXT("checks"),SmokeChecks);Result->SetStringField(TEXT("reviewType"),TEXT("world"));
            Result->SetStringField(TEXT("scope"),TEXT("Actual textured actors during normal ticks, viewport movement and the natural intro. Authored frames use rigid measured source/neck geometry and discrete painted keys; joint probes apply only to remaining legacy meshes. Exact-PNG pixel motion and human visual inspection are separate evidence."));
            Result->SetStringField(TEXT("directory"),ReviewRoot);Result->SetNumberField(TEXT("renderWidth"),RequestedResolution.X);Result->SetNumberField(TEXT("renderHeight"),RequestedResolution.Y);
            Result->SetArrayField(TEXT("cases"),Reviews);Result->SetNumberField(TEXT("npcIdentities"),ReviewedPeople.Num());Result->SetBoolField(TEXT("recordedNativeAudio"),RecordAudio);
            Result->SetNumberField(TEXT("captureMetadataVersion"),1);Result->SetNumberField(TEXT("queuedCaptures"),SmokeQueuedCaptures);Result->SetNumberField(TEXT("capturedDraws"),SmokeCapturedDraws);Result->SetNumberField(TEXT("invalidCaptures"),SmokeInvalidCaptures);
            if(RecordAudio) {Result->SetStringField(TEXT("nativeMasterAudio"),ReviewRoot/TEXT("Malediction-world-master.wav"));auto Mix=MakeShared<FJsonObject>();Mix->SetNumberField(TEXT("music"),MusicVolume);Mix->SetNumberField(TEXT("sfx"),SFXVolume);Mix->SetNumberField(TEXT("voice"),VoiceVolume);Result->SetObjectField(TEXT("nativeRecordingSettings"),Mix);Result->SetNumberField(TEXT("recordingDuration"),SmokeTime-RecordingAt);}
            TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Result->SetArrayField(TEXT("errors"),Errors);
            FString Json;FJsonSerializer::Serialize(Result,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("Logs/World-review.json")));
            UE_LOG(LogTemp,Display,TEXT("MALEDICTION WORLD REVIEW COMPLETE: %d cases, %d checks, %d failures"),Cases.Num(),SmokeChecks,SmokeErrors.Num());SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
        }
        const FWorldCase& Spec=Cases[CaseIndex];
        const Room& Room=WorldRooms()[static_cast<size_t>(Spec.Room)];
        const Person* Person=Spec.Person>=0?&Room.People[static_cast<size_t>(Spec.Person)]:nullptr;
        if(Phase==0) {
            ReleaseMovement();SelectedClass=Spec.Class;Head=0;Complexion=0;Accent=0;CharacterName=TEXT("World animation review");BeginCharacter();Area=Spec.Room;
            Flags.Add(TEXT("cell_open"));if(Spec.Armed)Flags.Add(TEXT("weapon"));else Flags.Remove(TEXT("weapon"));Combat.Unarmed=!Spec.Armed;
            Cleared.Empty();Dialogue.Empty();Toast.Empty();DialogueTime=0;ToastTime=0;EncounterCooldown=1000;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);
            if(Person&&!WorldPersonPresent(*Person,false))Flags.Add(TEXT("riot"));
            Frames.Empty();Probes.Empty();FrameIndex=0;UntexturedFrames=0;EmptyTextureFrames=0;Patrol=false;
            if(Spec.Intro) {
                Flags.Empty();Position=CellGateInside();Camera=Position;NativeKey(EKeys::E);
                SmokeCheck(Screen==EDemoScreen::Intro,Spec.Id+TEXT(": normal gate interaction starts the full scene"));
            }else if(Person) {
                const auto Motion=SampleWorldPerson(Room,*Person,Time,false);Patrol=Motion.Patrolling;
                Position=FVector2D(4.5,18.5);Camera=FVector2D(Motion.X,Motion.Y);
            }else {
                static const FVector2D Direction[]={FVector2D(0,1),FVector2D(1,0),FVector2D(0,-1),FVector2D(-1,0)};
                const FVector2D Ray=Spec.Direction<0?FVector2D(1,0):Direction[Spec.Direction];bool Found=false;
                for(int Y=16;Y<=20&&!Found;++Y)for(int X=12;X<=38&&!Found;++X) {
                    const FVector2D Start(X+.5,Y+.5);bool Clear=true;
                    for(int Step=0;Step<=32&&Clear;++Step){const FVector2D P=Start+Ray*(Step*.25);Clear=Walkable(static_cast<float>(P.X),static_cast<float>(P.Y));}
                    if(Clear){Position=Start;Camera=Start;Found=true;}
                }
                SmokeCheck(Found,Spec.Id+TEXT(": real collision-safe walking lane exists"));
                Facing=Spec.Direction<0?0:Spec.Direction;
            }
            IFileManager::Get().MakeDirectory(*(ReviewRoot/Spec.Id),true);Phase=1;PhaseAt=SmokeTime;return;
        }
        // Keep the focal NPC inside the actual camera. Its ordinary world
        // sampler supplies the actor location; no animation phase is changed.
        if(Person) {const auto Motion=SampleWorldPerson(Room,*Person,Time,false);Camera=FVector2D(Motion.X,Motion.Y);}
        if(Phase==1) {
            if(SmokeTime-PhaseAt<.18f)return;
            if(Person&&Patrol&&SmokeTime-PhaseAt<5.4f) {
                const float NowSpeed=SampleWorldPerson(Room,*Person,Time,false).Speed;
                const float FollowingSpeed=SampleWorldPerson(Room,*Person,Time+.45f,false).Speed;
                // Do not begin on the last two frames of a patrol. This reads
                // the immutable route, without advancing the game clock.
                if(NowSpeed<.30f||FollowingSpeed<.25f)return;
            }
            if(!Person&&!Spec.Intro&&Spec.Direction>=0) {
                // Real viewport stick values compensate for UE's configured
                // axis deadzone and follow the same screen-axis projection as
                // ordinary input. These fixtures retain logical world labels.
                static const FVector2D Axes[]={FVector2D(-1,-.5),FVector2D(1,-.5),FVector2D(1,.5),FVector2D(-1,.5)};
                NativeProcessedAnalog(EKeys::Gamepad_LeftX,static_cast<float>(Axes[Spec.Direction].X));NativeProcessedAnalog(EKeys::Gamepad_LeftY,static_cast<float>(Axes[Spec.Direction].Y));
            }
            Phase=2;CaseAt=SmokeTime;NextCapture=SmokeTime+.1f;return;
        }
        if(Phase==2) {
            if(Spec.Intro&&Screen!=EDemoScreen::Intro&&SmokeTime-CaseAt>30) {Phase=3;return;}
            if(SmokeTime>=NextCapture) {
                const FString Relative=Spec.Id/FString::Printf(TEXT("%04d.png"),FrameIndex++);
                NextCapture=SmokeTime+1.f/12.f;
                auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("file"),Relative);Frame->SetNumberField(TEXT("time"),SmokeTime-CaseAt);
                Frame->SetStringField(TEXT("captureActor"),Spec.Intro?TEXT("intro_"):Spec.Actor);
                Frame->SetNumberField(TEXT("gameTime"),Time);Frame->SetNumberField(TEXT("texturedVisuals"),TexturedVisualCount);Frame->SetNumberField(TEXT("untexturedPrimitives"),UntexturedPrimitiveCount);
                TArray<TSharedPtr<FJsonValue>> Actors;
                for(const auto& W:ActorRenderWitnesses) {
                    if(Spec.Intro&&W.Player)HadPlayerInIntro=true;
                    if(Spec.Intro?!W.Id.StartsWith(TEXT("intro_")):W.Id!=Spec.Actor)continue;
                    FWorldProbe& P=Probes.FindOrAdd(W.Id);const FVector2D World(W.WorldX,W.WorldY);
                    if(!P.Samples){P.FirstWorld=World;P.MinimumWorld=World;P.MaximumWorld=World;}P.LastWorld=World;++P.Samples;if(W.Moving&&W.Speed>.01f)++P.MovingSamples;
                    P.MinimumWorld.X=FMath::Min(P.MinimumWorld.X,World.X);P.MinimumWorld.Y=FMath::Min(P.MinimumWorld.Y,World.Y);
                    P.MaximumWorld.X=FMath::Max(P.MaximumWorld.X,World.X);P.MaximumWorld.Y=FMath::Max(P.MaximumWorld.Y,World.Y);
                    if(Person)P.PositionSafe&=WorldActorPositionSafe(Room,W.WorldX,W.WorldY);
                    P.Textured&=W.Textured;P.Visible&=W.Visible;P.Triangles=FMath::Max(P.Triangles,W.Triangles);P.Cells.Add(W.Cell);P.States.Add(W.State);P.Sheets.Add(W.Sheet);
                    if(W.Authored) {
                        ++P.AuthoredSamples;const FString Key=FString::Printf(TEXT("%s:%d"),*W.Sheet,W.Cell);P.AuthoredFrames.Add(Key);
                        if(W.Moving&&W.Speed>.01f){++P.AuthoredMovingSamples;P.AuthoredMovingFrames.Add(Key);}
                        unsigned BankCount=0;const AuthoredBank* Banks=AuthoredBanks(BankCount),*Bank=nullptr;
                        for(unsigned I=0;I<BankCount;++I)if(W.AuthoredBankName==UTF8_TO_TCHAR(AuthoredBankKey(Banks[I]))){Bank=&Banks[I];break;}
                        bool Valid=Bank&&ValidAuthoredBank(*Bank)&&W.Cell>=0&&static_cast<unsigned>(W.Cell)<Bank->Count
                            &&W.AuthoredZeroDeformation&&W.AuthoredZeroBlend&&W.AuthoredHeight>0&&!W.MeasuredLandmarksAvailable;
                        if(Valid) {
                            const auto& Painted=Bank->Frames[W.Cell];const float Start=W.Cell?Bank->Frames[W.Cell-1].EndFraction:0;
                            const auto Neck=AuthoredBodyPoint(Painted,Painted.Appearance.NeckX,Painted.Appearance.NeckY,W.ScreenX,W.ScreenY,W.AuthoredHeight,1,W.AuthoredMirrored);
                            Valid=W.AuthoredBodyTriangles==static_cast<int>(AuthoredSourcePatchCount(Painted)*2)
                                &&Bank->Context.Player==W.Player&&(W.Player?static_cast<int>(Bank->Context.Class)==Spec.Class:static_cast<int>(Bank->Context.Kind)==W.Kind)
                                &&W.AuthoredPurpose==static_cast<int>(Bank->Purpose)&&W.AuthoredDirection==static_cast<int>(Bank->Direction)&&W.AuthoredWorldAction==static_cast<int>(Bank->WorldAction)
                                &&FMath::Abs(W.AuthoredSelectedStart-Start)<.0001f&&FMath::Abs(W.AuthoredSelectedEnd-Painted.EndFraction)<.0001f
                                &&W.AuthoredProgress>=Start-.0001f&&W.AuthoredProgress<=Painted.EndFraction+.0001f
                                &&FMath::Abs(W.AuthoredNeckX-Neck.X)<.01f&&FMath::Abs(W.AuthoredNeckY-Neck.Y)<.01f
                                &&FMath::Abs(W.AuthoredHeadJointX-Neck.X)<.01f&&FMath::Abs(W.AuthoredHeadJointY-Neck.Y)<.01f;
                        }
                        P.AuthoredValid&=Valid;P.Finite&=FMath::IsFinite(W.AuthoredNeckX)&&FMath::IsFinite(W.AuthoredNeckY)&&FMath::IsFinite(W.AuthoredProgress);
                        if(W.State==TEXT("Walk")){P.DirectionalCells.Add(W.Cell);P.DirectionalValid&=Valid&&Bank->Purpose==AuthoredBankPurpose::Locomotion&&Bank->WorldAction==AuthoredWorldAction::Walk;}
                    }
                    else if(!W.Player) {
                        const bool Directional=W.Sheet.EndsWith(TEXT("_world_atlas"));
                        if(Directional) {
                            P.DirectionalCells.Add(W.Cell);P.DirectionalValid&=W.Cell>=0&&W.Cell<16;
                            if(Person) {
                                const bool Civilian=Person->Kind==EnemyKind::Prisoner&&!HostilePerson(*Person)&&Person->Variant%3!=0;
                                P.DirectionalValid&=W.Sheet==UTF8_TO_TCHAR(WorldActorSheetNames[WorldActorSheetIndex(Person->Kind,Civilian)]);
                            }
                        }
                        if(W.State==TEXT("Walk"))P.DirectionalValid&=Directional&&W.Cell>=4&&W.Cell<16;
                    }
                    if(!W.Authored) {
                        ++P.LegacySamples;
                        const FVector2D Points[]={FVector2D(W.LeftFootX,W.LeftFootY),FVector2D(W.RightFootX,W.RightFootY),FVector2D(W.LeftKneeX,W.LeftKneeY),FVector2D(W.RightKneeX,W.RightKneeY),FVector2D(W.HandX,W.HandY),FVector2D(W.RearHandX,W.RearHandY),FVector2D(W.HeadX,W.HeadY)};
                        for(int I=0;I<7;++I) {
                            const FVector2D Point=Points[I]-FVector2D(W.ScreenX,W.ScreenY);P.Finite&=FMath::IsFinite(Point.X)&&FMath::IsFinite(Point.Y);
                            P.Minimum[I].X=FMath::Min(P.Minimum[I].X,Point.X);P.Minimum[I].Y=FMath::Min(P.Minimum[I].Y,Point.Y);P.Maximum[I].X=FMath::Max(P.Maximum[I].X,Point.X);P.Maximum[I].Y=FMath::Max(P.Maximum[I].Y,Point.Y);
                        }
                    }
                    Actors.Add(MakeShared<FJsonValueObject>(SmokeActorWitnessJSON(W)));
                    if(Spec.Intro)ReviewedIntro.Add(W.Id);
                }
                Frame->SetArrayField(TEXT("actors"),Actors);Frames.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(ReviewRoot/Relative,Frame);
                if(UntexturedPrimitiveCount)++UntexturedFrames;if(TexturedVisualCount<=0)++EmptyTextureFrames;
            }
            bool CoverageReady=true;
            if(Person&&Patrol) {const FWorldProbe* P=Probes.Find(Spec.Actor);CoverageReady=P&&P->MovingSamples>=3&&P->DirectionalCells.Num()>=2&&(P->MaximumWorld-P->MinimumWorld).Size()>.04;}
            if((!Spec.Intro&&SmokeTime-CaseAt>=1.35f&&(CoverageReady||SmokeTime-CaseAt>5.f))||(Spec.Intro&&SmokeTime-CaseAt>38))Phase=3;
            return;
        }
        if(Phase==3) {
            ReleaseMovement();
            SmokeCheck(Frames.Num()>=6,Spec.Id+TEXT(": real-frame temporal coverage"));
            SmokeCheck(UntexturedFrames==0&&EmptyTextureFrames==0,Spec.Id+TEXT(": every sampled draw uses loaded texture visuals without untextured primitives"));
            TArray<TSharedPtr<FJsonValue>> Summaries;
            for(const auto& Entry:Probes) {
                const FWorldProbe& P=Entry.Value;const FString Label=Spec.Id+TEXT(" / ")+Entry.Key;
                SmokeCheck(P.Samples>=6&&P.Textured&&P.Triangles>0&&P.Finite,Label+TEXT(": actual finite textured actor mesh rendered over time"));
                if(Person||Spec.Intro)SmokeCheck(P.DirectionalValid,Label+TEXT(": actual NPC directional sheet matches its role and walking uses painted locomotion frames"));
                if(!Spec.Intro)SmokeCheck(P.Visible,Label+TEXT(": focal actor remains visible"));
                if(P.AuthoredSamples)SmokeCheck(P.AuthoredValid&&P.AuthoredFrames.Num()>=2,Label+TEXT(": complete painted keys advance with exact rigid source geometry and no synthetic joint probes"));
                else SmokeCheck(P.Range(4)>.015f&&P.Range(5)>.015f,Label+TEXT(": both legacy deformed arm attachments move relative to the actor"));
                if(!Spec.Intro&&(Patrol||Spec.Direction>=0)) {
                    if(P.AuthoredMovingSamples)SmokeCheck(P.AuthoredMovingSamples>=3&&P.AuthoredMovingFrames.Num()>=2,Label+TEXT(": actual walking advances multiple complete drawn locomotion frames"));
                    else SmokeCheck(P.MovingSamples>=3&&P.Range(0)>.015f&&P.Range(1)>.015f&&P.Range(2)>.015f&&P.Range(3)>.015f,Label+TEXT(": both legacy feet and knees articulate during actual walking"));
                    if(!Person) {
                        SmokeCheck(FVector2D::Distance(P.FirstWorld,P.LastWorld)>.5&&P.Cells.Num()>=2,Label+TEXT(": held viewport input moves the player and advances painted walk poses"));
                        static const FVector2D Directions[]={FVector2D(0,1),FVector2D(1,0),FVector2D(0,-1),FVector2D(-1,0)};
                        const FVector2D Travel=P.LastWorld-P.FirstWorld,Expected=Directions[Spec.Direction];
                        SmokeCheck(FVector2D::DotProduct(Travel,Expected)>.5&&FMath::Abs(Travel.X*Expected.Y-Travel.Y*Expected.X)<.08,Label+TEXT(": native processed stick follows the named logical world direction"));
                    }
                    else SmokeCheck(P.PositionSafe&&(P.MaximumWorld-P.MinimumWorld).Size()>.04&&P.DirectionalCells.Num()>=2,Label+TEXT(": the rendered patrol travels safely and advances genuine painted directional walk frames"));
                }else if(!Spec.Intro&&!P.AuthoredSamples)SmokeCheck(P.Range(6)>.015f,Label+TEXT(": idle or social breathing moves the legacy deformed head"));
                Summaries.Add(MakeShared<FJsonValueObject>(ProbeJSON(Entry.Key,P)));
            }
            if(Spec.Intro) {
                SmokeCheck(Probes.Num()==4&&Screen==EDemoScreen::Explore&&!HadPlayerInIntro,Spec.Id+TEXT(": natural scene completes with four actors and no player sprite"));
                auto HasState=[&](const TCHAR* Id,const TCHAR* State){const FWorldProbe* P=Probes.Find(Id);return P&&P->States.Contains(State);};
                SmokeCheck(HasState(TEXT("intro_Brack"),TEXT("deal_cards"))&&HasState(TEXT("intro_Hobb"),TEXT("laugh"))&&HasState(TEXT("intro_Rusk"),TEXT("drink")),Spec.Id+TEXT(": actual card dealing laughter and rum gestures render"));
                SmokeCheck(HasState(TEXT("intro_Unbound"),TEXT("Walk"))&&HasState(TEXT("intro_Unbound"),TEXT("BossFist"))&&HasState(TEXT("intro_Rusk"),TEXT("Walk")),Spec.Id+TEXT(": entering creature approaching gaoler and creature strikes use articulated motion"));
                SmokeCheck(HasState(TEXT("intro_Brack"),TEXT("Hurt"))&&HasState(TEXT("intro_Hobb"),TEXT("Death"))&&HasState(TEXT("intro_Rusk"),TEXT("Downed")),Spec.Id+TEXT(": natural strike reaction death and downed poses render"));
            }else {SmokeCheck(Probes.Contains(Spec.Actor),Spec.Id+TEXT(": requested persistent actor appears in actual render witnesses"));if(Person)ReviewedPeople.Add(Spec.Actor);}
            auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("id"),Spec.Id);Item->SetStringField(TEXT("actor"),Spec.Actor);Item->SetNumberField(TEXT("room"),Spec.Room);Item->SetBoolField(TEXT("patrol"),Patrol);Item->SetBoolField(TEXT("intro"),Spec.Intro);
            Item->SetArrayField(TEXT("frames"),Frames);Item->SetArrayField(TEXT("actorSummaries"),Summaries);Reviews.Add(MakeShared<FJsonValueObject>(Item));
            ++CaseIndex;Phase=0;return;
        }
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionAnimationReview"))) {
        // A separate temporal review keeps the full feature smoke independent.
        // Fixtures only prepare legal states. Native viewport controls start
        // each action; the ordinary Tick plays every event at its real speed.
        struct FReviewCase {
            const TCHAR* Id;ClassId Class;ActionId Action;AnimationId Expected;
            EnemyKind Enemy=EnemyKind::Guard;int Variant=0;bool EnemyEvent=false;bool OpeningDialogue=false;bool Reduced=false;
        };
        static const FReviewCase Cases[]={
            {TEXT("01-vampire-dagger"),ClassId::Vampire,ActionId::Attack,AnimationId::DaggerSlash},
            {TEXT("02-vampire-bite"),ClassId::Vampire,ActionId::Bite,AnimationId::VampireBite},
            {TEXT("03-vampire-blood-lance"),ClassId::Vampire,ActionId::BloodProjectile,AnimationId::BloodProjectile},
            {TEXT("04-vampire-siphon"),ClassId::Vampire,ActionId::LifeSiphon,AnimationId::LifeSiphon},
            {TEXT("05-werewolf-axe"),ClassId::Werewolf,ActionId::Attack,AnimationId::AxeChop},
            {TEXT("06-werewolf-scratch"),ClassId::Werewolf,ActionId::Scratch,AnimationId::WolfScratch},
            {TEXT("07-werewolf-bite"),ClassId::Werewolf,ActionId::SavageBite,AnimationId::SavageBite},
            {TEXT("08-werewolf-cleave"),ClassId::Werewolf,ActionId::RendingCleave,AnimationId::RendingCleave},
            {TEXT("09-necromancer-bolt"),ClassId::Necromancer,ActionId::SoulBolt,AnimationId::SoulBolt},
            {TEXT("10-necromancer-staff"),ClassId::Necromancer,ActionId::StaffStrike,AnimationId::StaffStrike},
            {TEXT("11-necromancer-drain"),ClassId::Necromancer,ActionId::GraveDrain,AnimationId::GraveDrain},
            {TEXT("12-necromancer-shackle"),ClassId::Necromancer,ActionId::SoulShackle,AnimationId::SoulShackle},
            {TEXT("13-necromancer-verdict"),ClassId::Necromancer,ActionId::NightsVerdict,AnimationId::NightsVerdict},
            {TEXT("14-necromancer-focus"),ClassId::Necromancer,ActionId::RangedAttack,AnimationId::StaffStrike,EnemyKind::Prisoner,1},
            {TEXT("15-vampire-defend"),ClassId::Vampire,ActionId::Defend,AnimationId::Defend},
            {TEXT("16-werewolf-defend"),ClassId::Werewolf,ActionId::Defend,AnimationId::Defend},
            {TEXT("17-necromancer-defend"),ClassId::Necromancer,ActionId::Defend,AnimationId::Defend},
            {TEXT("18-vampire-heal"),ClassId::Vampire,ActionId::HealingDraught,AnimationId::Drink},
            {TEXT("19-werewolf-heal"),ClassId::Werewolf,ActionId::HealingDraught,AnimationId::Drink},
            {TEXT("20-necromancer-heal"),ClassId::Necromancer,ActionId::HealingDraught,AnimationId::Drink},
            {TEXT("21-vampire-tonic"),ClassId::Vampire,ActionId::ResourceTonic,AnimationId::Drink},
            {TEXT("22-werewolf-tonic"),ClassId::Werewolf,ActionId::ResourceTonic,AnimationId::Drink},
            {TEXT("23-necromancer-tonic"),ClassId::Necromancer,ActionId::ResourceTonic,AnimationId::Drink},
            {TEXT("24-vampire-flee"),ClassId::Vampire,ActionId::Flee,AnimationId::Flee},
            {TEXT("25-werewolf-flee"),ClassId::Werewolf,ActionId::Flee,AnimationId::Flee},
            {TEXT("26-necromancer-flee"),ClassId::Necromancer,ActionId::Flee,AnimationId::Flee},
            {TEXT("27-vampire-bow"),ClassId::Vampire,ActionId::RangedAttack,AnimationId::DaggerSlash,EnemyKind::Guard,1},
            {TEXT("28-werewolf-crossbow"),ClassId::Werewolf,ActionId::RangedAttack,AnimationId::AxeChop,EnemyKind::Guard,1},
            {TEXT("29-guard-baton"),ClassId::Vampire,ActionId::Defend,AnimationId::GuardBaton,EnemyKind::Guard,0,true,true},
            {TEXT("30-prisoner-shiv"),ClassId::Vampire,ActionId::Defend,AnimationId::PrisonerShiv,EnemyKind::Prisoner,0,true,true},
            {TEXT("31-infected-lunge"),ClassId::Vampire,ActionId::Defend,AnimationId::InfectedLunge,EnemyKind::Infected,0,true},
            {TEXT("32-undead-claw"),ClassId::Vampire,ActionId::Defend,AnimationId::UndeadClaw,EnemyKind::Undead,0,true},
            {TEXT("33-acolyte-hex"),ClassId::Vampire,ActionId::Defend,AnimationId::AcolyteHex,EnemyKind::Acolyte,0,true,true},
            {TEXT("34-boss-fist"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true,true},
            {TEXT("35-boss-windup"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossWindup,EnemyKind::Boss,2,true},
            {TEXT("36-boss-slam"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossSlam,EnemyKind::Boss,3,true},
            {TEXT("37-boss-enrage"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossEnrage,EnemyKind::Boss,4,true},
            {TEXT("38-boss-heavy-fist"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true},
            {TEXT("39-enemy-death"),ClassId::Necromancer,ActionId::StaffStrike,AnimationId::Death,EnemyKind::Guard,6,true},
            {TEXT("40-player-death"),ClassId::Necromancer,ActionId::Defend,AnimationId::Death,EnemyKind::Boss,7,false},
            {TEXT("44-boss-fist-vampire"),ClassId::Vampire,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true},
            {TEXT("45-boss-fist-necromancer"),ClassId::Necromancer,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true},
            {TEXT("46-boss-heavy-fist-vampire"),ClassId::Vampire,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true},
            {TEXT("47-boss-heavy-fist-necromancer"),ClassId::Necromancer,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true},
            {TEXT("48-boss-fist-reduced-vampire"),ClassId::Vampire,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true,false,true},
            {TEXT("49-boss-fist-reduced-werewolf"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true,false,true},
            {TEXT("50-boss-fist-reduced-necromancer"),ClassId::Necromancer,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,0,true,false,true},
            {TEXT("51-boss-heavy-fist-reduced-vampire"),ClassId::Vampire,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true,false,true},
            {TEXT("52-boss-heavy-fist-reduced-werewolf"),ClassId::Werewolf,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true,false,true},
            {TEXT("53-boss-heavy-fist-reduced-necromancer"),ClassId::Necromancer,ActionId::Defend,AnimationId::BossFist,EnemyKind::Boss,5,true,false,true},
            {TEXT("41-vampire-unarmed"),ClassId::Vampire,ActionId::Attack,AnimationId::UnarmedStrike,EnemyKind::Guard,8},
            {TEXT("42-werewolf-unarmed"),ClassId::Werewolf,ActionId::Attack,AnimationId::UnarmedStrike,EnemyKind::Guard,8},
            {TEXT("43-necromancer-unarmed"),ClassId::Necromancer,ActionId::Attack,AnimationId::UnarmedStrike,EnemyKind::Guard,8}
        };
        static int CaseIndex=-1,Phase=0,FrameIndex=0;
        static float PhaseAt=0,CaseAt=0,NextCapture=0,RecordingAt=0;
        static TArray<TSharedPtr<FJsonValue>> Reviews,Frames,Queue;
        static TSet<int> Visited;
        static TSet<int> SampledPhases;
        static TSet<int> RenderedPhases;
        static TSet<FIntPoint> RenderedHands,RenderedHeads;
        static int MaxTriangles=0,MaxBloodParticles=0,MaxBloodStains=0;
        static float MaxTravel=0,MaxPoseBlend=0;
        static int FistContactSamples=0;
        static bool FistContactCorrect=true;
        static float MaxFistGapX=0,MaxFistGapY=0;
        static int BossContactSamples=0,BossBloodSamples=0,StageSamples=0;
        static int PaintedContactSamples=0,SlamGroundSamples=0,SlamBloodSamples=0;
        static bool SlamGroundCorrect=true;static float MaxSlamGroundError=0;
        static bool BossContactCorrect=true,BossBodyCorrect=true,StageScaleCorrect=true,EffectAnchorsCorrect=true,BloodAnchorsCorrect=true;
        static bool PaintedContactCorrect=true;
        static float MaxBossContactGapX=0,MaxBossContactGapY=0,MaxEffectAnchorError=0,MaxBloodAnchorError=0;
        static int ExpectedEventIndex=-1,ValueIndex=-1,ValueTarget=-1,BeforeValueSamples=0,AfterValueSamples=0,FollowingValueSamples=0;
        static float InitialValue=0,ContactValue=0;
        static bool BeforeValueCorrect=true,AfterValueCorrect=true,FollowingValueCorrect=true;
        static FString ReviewRoot;
        static float AnimationPreviousUnfocused=0,AnimationPreviousVolume=1;
        static double AnimationRecordingWallRequestedAt=0,AnimationRecordingWallReturnedAt=0,CaseWallAt=0;
        const int CaseCount=static_cast<int>(UE_ARRAY_COUNT(Cases));
        if(CaseIndex<0) {
            if(SmokeTime<1)return;
            FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
            if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\")))Tag=TEXT("Native");
            ReviewRoot=FPaths::ProjectSavedDir()/TEXT("AnimationReview")/Tag;
            IFileManager::Get().MakeDirectory(*ReviewRoot,true);
            SmokeBeginCaptureBinding();
            RequestedResolution=Viewport?Viewport->GetSizeXY():FIntPoint::ZeroValue;
            ReducedMotion=false;SmokeAtlasReview=-1;Brightness=1;MusicVolume=.70f;SFXVolume=.72f;VoiceVolume=1.f;RecordingAt=SmokeTime;
            if(RecordAudio) {
                AnimationPreviousUnfocused=FApp::GetUnfocusedVolumeMultiplier();AnimationPreviousVolume=FApp::GetVolumeMultiplier();
                FApp::SetUnfocusedVolumeMultiplier(1);FApp::SetVolumeMultiplier(1);
                AnimationRecordingWallRequestedAt=FPlatformTime::Seconds();UAudioMixerBlueprintLibrary::StartRecordingOutput(this,300);AnimationRecordingWallReturnedAt=FPlatformTime::Seconds();
            }
            CaseIndex=FParse::Param(FCommandLine::Get(),TEXT("MaledictionUnarmedReview"))?CaseCount-3:0;Phase=0;
        }
        if(CaseIndex>=CaseCount) {
            if(Phase==8) {
                if(RecordAudio)UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("Malediction-animation-master"),ReviewRoot);
                Phase=9;PhaseAt=SmokeTime;return;
            }
            if(SmokeTime-PhaseAt<5)return;
            if(RecordAudio) {
                TArray<uint8> Bytes;FWaveModInfo Wave;int Peak=0;double Squares=0;int64 Count=0,Clipped=0;
                const FString File=ReviewRoot/TEXT("Malediction-animation-master.wav");
                const bool Valid=FFileHelper::LoadFileToArray(Bytes,*File)&&Wave.ReadWaveInfo(Bytes.GetData(),Bytes.Num())&&Wave.pBitsPerSample&&*Wave.pBitsPerSample==16;
                if(Valid)for(uint32 I=0;I+1<Wave.SampleDataSize;I+=2) {int16 Sample;FMemory::Memcpy(&Sample,Wave.SampleDataStart+I,sizeof(Sample));Peak=FMath::Max(Peak,FMath::Abs(static_cast<int>(Sample)));Squares+=static_cast<double>(Sample)*Sample;++Count;if(Sample==MIN_int16||Sample==MAX_int16)++Clipped;}
                SmokeCheck(Valid&&Peak>32&&Count>0&&FMath::Sqrt(Squares/FMath::Max<int64>(1,Count))/32768.>.0001,TEXT("Temporal animation master contains audible native PCM"));
                SmokeCheck(Valid&&Count>0&&Clipped==0,TEXT("Louder music voice and combat mix contains no clipped native PCM samples"));
                FApp::SetUnfocusedVolumeMultiplier(AnimationPreviousUnfocused);FApp::SetVolumeMultiplier(AnimationPreviousVolume);
            }
            SmokeCheck(PeakEffects<=3,TEXT("Natural animation sequences respect the live three-effect limit"));
            SmokeCheck(SmokeQueuedCaptures>0&&SmokeCapturedDraws==SmokeQueuedCaptures&&SmokeInvalidCaptures==0&&!SmokePendingCapture.IsValid(),TEXT("Every combat PNG is bound to its exact processed HUD draw"));
            auto Root=MakeShared<FJsonObject>();Root->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Root->SetNumberField(TEXT("checks"),SmokeChecks);
            Root->SetStringField(TEXT("scope"),TEXT("Native viewport controls followed by natural real-tick animation queues and temporal screenshots. Fixtures prepare legal states; no animation clock is advanced manually. Animated evidence still requires visual review."));
            Root->SetStringField(TEXT("directory"),ReviewRoot);Root->SetNumberField(TEXT("renderWidth"),RequestedResolution.X);Root->SetNumberField(TEXT("renderHeight"),RequestedResolution.Y);
            Root->SetBoolField(TEXT("recordedNativeAudio"),RecordAudio);
            Root->SetNumberField(TEXT("captureMetadataVersion"),1);Root->SetNumberField(TEXT("queuedCaptures"),SmokeQueuedCaptures);Root->SetNumberField(TEXT("capturedDraws"),SmokeCapturedDraws);Root->SetNumberField(TEXT("invalidCaptures"),SmokeInvalidCaptures);
            Root->SetStringField(TEXT("reviewSubset"),FParse::Param(FCommandLine::Get(),TEXT("MaledictionDrinkReview"))?TEXT("authored-drink"):FParse::Param(FCommandLine::Get(),TEXT("MaledictionFocusReview"))?TEXT("authored-focus"):FParse::Param(FCommandLine::Get(),TEXT("MaledictionBossReview"))?TEXT("boss-contact"):FParse::Param(FCommandLine::Get(),TEXT("MaledictionUnarmedReview"))?TEXT("unarmed"):TEXT("complete-combat"));
            if(RecordAudio) {
                Root->SetStringField(TEXT("nativeMasterAudio"),ReviewRoot/TEXT("Malediction-animation-master.wav"));
                auto Mix=MakeShared<FJsonObject>();Mix->SetNumberField(TEXT("music"),MusicVolume);Mix->SetNumberField(TEXT("sfx"),SFXVolume);Mix->SetNumberField(TEXT("voice"),VoiceVolume);Root->SetObjectField(TEXT("nativeRecordingSettings"),Mix);
                auto Monotonic=MakeShared<FJsonObject>();Monotonic->SetNumberField(TEXT("recordingRequested"),AnimationRecordingWallRequestedAt);Monotonic->SetNumberField(TEXT("recordingReturned"),AnimationRecordingWallReturnedAt);Root->SetObjectField(TEXT("nativeRecordingMonotonic"),Monotonic);
            }
            Root->SetArrayField(TEXT("cases"),Reviews);
            TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Root->SetArrayField(TEXT("errors"),Errors);
            FString Json;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("Logs/Animation-review.json")));
            UE_LOG(LogTemp,Display,TEXT("MALEDICTION ANIMATION REVIEW COMPLETE: %d cases, %d checks, %d failures"),CaseCount,SmokeChecks,SmokeErrors.Num());
            SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
        }
        FReviewCase Spec=Cases[CaseIndex];
        const bool DrinkSubset=FParse::Param(FCommandLine::Get(),TEXT("MaledictionDrinkReview"));
        const bool FocusSubset=FParse::Param(FCommandLine::Get(),TEXT("MaledictionFocusReview"));
        if(FocusSubset&&(Spec.Class!=ClassId::Necromancer||Spec.Action!=ActionId::RangedAttack)) {++CaseIndex;Phase=CaseIndex>=CaseCount?8:0;return;}
        if(FocusSubset&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionFocusReduced")))Spec.Reduced=true;
        int DrinkClass=-1;FParse::Value(FCommandLine::Get(),TEXT("MaledictionDrinkClass="),DrinkClass);
        if(DrinkSubset&&(Spec.Expected!=AnimationId::Drink||Spec.Class==ClassId::Werewolf||(DrinkClass>=0&&static_cast<int>(Spec.Class)!=DrinkClass))) {++CaseIndex;Phase=CaseIndex>=CaseCount?8:0;return;}
        if(DrinkSubset&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionDrinkReduced")))Spec.Reduced=true;
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionBossReview"))&&Spec.Expected!=AnimationId::BossFist) {++CaseIndex;Phase=CaseIndex>=CaseCount?8:0;return;}
        auto SampleReviewStage=[&](const AnimationEvent& Event,float Elapsed) {
            const bool BossArena=std::any_of(Combat.Enemies.begin(),Combat.Enemies.end(),[](const Fighter& Enemy){return Enemy.Kind==EnemyKind::Boss;});
            const CombatStageLayout Stage=MakeCombatStageLayout(BossArena);
            const int Subject=AnimationPresentedActor(Event);
            CombatAnimationContext ActorContext{Combat.Class,EnemyKind::Guard,Subject<0,false};
            ActorContext.Ranged=ActorContext.Player&&IsAttackAnimation(Event.Type)&&Event.Action==ActionId::RangedAttack;
            if(Subject>=0&&Subject<static_cast<int>(Combat.Enemies.size()))ActorContext.Kind=Combat.Enemies[static_cast<size_t>(Subject)].Kind;
            CombatAnimationContext TargetContext{Combat.Class,EnemyKind::Guard,Event.Target<0,false};
            if(Event.Target>=0&&Event.Target<static_cast<int>(Combat.Enemies.size()))TargetContext.Kind=Combat.Enemies[static_cast<size_t>(Event.Target)].Kind;
            const auto TargetActor=MakeCombatActor(Stage,TargetContext,Event.Target,static_cast<int>(Combat.Enemies.size()));
            const auto Authored=SampleAuthoredCombat(Event.Type,ActorContext,Elapsed,ActorContext.Player&&Combat.Unarmed&&!ActorContext.Ranged,ReducedMotion,ActorContext.Player?Head:0);
            if(Authored)return SampleAuthoredMotion(Authored,Event.Type,ActorContext,Elapsed,ReducedMotion);
            return SampleStageMotion(Stage,Event.Type,ActorContext,Elapsed,TargetActor.Height,ReducedMotion,Head);
        };
        if(Phase==0) {
            ReducedMotion=Spec.Reduced;
            if(DrinkSubset||FocusSubset) {int ReviewHead=0;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewHead="),ReviewHead);
                SmokeCheck(ReviewHead>=0&&ReviewHead<=3,TEXT("Action review explicitly selects an approved attached head"));Head=FMath::Clamp(ReviewHead,0,3);}
            SelectedClass=static_cast<int>(Spec.Class);CharacterName=TEXT("Animation review");Combat.SetClass(Spec.Class,TCHAR_TO_UTF8(*CharacterName));Combat.GrantXP(260);
            Combat.Player.Health=Combat.Player.MaxHealth*3/4;Combat.Player.Resource=Spec.Action==ActionId::ResourceTonic?10:100;
            BloodHistory.Reset();Combat.BeginBattle({Spec.Enemy},Spec.Enemy!=EnemyKind::Boss);Combat.Enemies[0].MaxHealth=240;Combat.Enemies[0].Health=240;
            if(Spec.Variant==2)Combat.Enemies[0].TurnsTaken=1;
            if(Spec.Variant==3)Combat.Enemies[0].SlamTelegraphed=true;
            if(Spec.Variant==4)Combat.Enemies[0].Health=70;
            if(Spec.Variant==5)Combat.Enemies[0].HeavyTelegraphed=true;
            if(Spec.Variant==6)Combat.Enemies[0].Health=1;
            if(Spec.Variant==7)Combat.Player.Health=1;
            Flags.Add(TEXT("weapon"));Flags.Remove(TEXT("ranged"));if(Spec.Variant==1){Flags.Add(TEXT("armory_chest"));Combat.HasRangedWeapon=true;}
            Combat.Unarmed=Spec.Variant==8||(DrinkSubset&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionDrinkUnarmed")));if(Combat.Unarmed)Flags.Remove(TEXT("weapon"));
            Area=Spec.Enemy==EnemyKind::Boss?5:CaseIndex%5;ActiveEncounter=TEXT("animation_review");ActiveTitle=Spec.Id;Target=0;CombatMenu=0;AnimationIndex=-1;AnimationTime=0;
            DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);EnemyDisplayHP={static_cast<float>(Combat.Enemies[0].Health)};
            SetScreen(EDemoScreen::Combat);ScreenTime=1;Frames.Empty();Queue.Empty();Visited.Empty();SampledPhases.Empty();RenderedPhases.Empty();RenderedHands.Empty();RenderedHeads.Empty();MaxTriangles=0;MaxBloodParticles=0;MaxBloodStains=0;MaxTravel=0;MaxPoseBlend=0;FrameIndex=0;CaseAt=SmokeTime;NextCapture=SmokeTime;Phase=1;PhaseAt=SmokeTime;
            CaseWallAt=FPlatformTime::Seconds();
            BattleBarkTime=-100;BattleBarkCount=0;
            if(Spec.OpeningDialogue)AddBattleBark(0,false,true);
            ExpectedEventIndex=-1;ValueIndex=-1;BeforeValueSamples=0;AfterValueSamples=0;FollowingValueSamples=0;BeforeValueCorrect=true;AfterValueCorrect=true;FollowingValueCorrect=true;
            FistContactSamples=0;FistContactCorrect=true;MaxFistGapX=0;MaxFistGapY=0;
            BossContactSamples=0;BossBloodSamples=0;StageSamples=0;BossContactCorrect=true;BossBodyCorrect=true;StageScaleCorrect=true;EffectAnchorsCorrect=true;BloodAnchorsCorrect=true;
            MaxBossContactGapX=0;MaxBossContactGapY=0;MaxEffectAnchorError=0;MaxBloodAnchorError=0;
            PaintedContactSamples=0;PaintedContactCorrect=true;SlamGroundSamples=0;SlamBloodSamples=0;SlamGroundCorrect=true;MaxSlamGroundError=0;
            IFileManager::Get().MakeDirectory(*(ReviewRoot/Spec.Id),true);
        }else if(Phase==1&&SmokeTime-PhaseAt>.18f) {
            if(Spec.OpeningDialogue)SmokeCheck(Voice&&Voice->IsPlaying()&&!Dialogue.IsEmpty(),FString(Spec.Id)+TEXT(": actual opening dialogue and voice start before the action"));
            if(Spec.Action==ActionId::HealingDraught||Spec.Action==ActionId::ResourceTonic)NativeClick(TEXT("items"));
            else if(Spec.Action==ActionId::Attack||Spec.Action==ActionId::RangedAttack)NativeClick(TEXT("attack"));
            else if(Spec.Action!=ActionId::Defend&&Spec.Action!=ActionId::Flee)NativeClick(TEXT("skills"));
            Phase=2;PhaseAt=SmokeTime;
        }else if(Phase==2&&SmokeTime-PhaseAt>(Spec.OpeningDialogue?6.4f:.18f)) {
            const FString Id=Spec.Action==ActionId::Attack?TEXT("melee"):Spec.Action==ActionId::RangedAttack?TEXT("ranged"):Spec.Action==ActionId::Defend?TEXT("defend"):Spec.Action==ActionId::Flee?TEXT("flee"):FString::Printf(TEXT("action_%d"),static_cast<int>(Spec.Action));
            const float InitialPlayerHP=DisplayHP,InitialResource=DisplayResource,InitialEnemyHP=EnemyDisplayHP[0];
            NativeClick(Id);
            SmokeCheck(Combat.Round==1&&AnimationIndex>=0,FString(Spec.Id)+TEXT(": native action starts one natural turn"));
            const bool Found=std::any_of(Combat.LastAnimations.begin(),Combat.LastAnimations.end(),[&](const AnimationEvent& E){return E.Type==Spec.Expected&&(Spec.EnemyEvent?E.Actor>=0:E.Actor<0);});
            SmokeCheck(Found,FString(Spec.Id)+TEXT(": intended class/enemy animation is queued"));
            for(int I=0;I<static_cast<int>(Combat.LastAnimations.size());++I) {
                const auto& E=Combat.LastAnimations[static_cast<size_t>(I)];
                if(E.Type==Spec.Expected&&(Spec.EnemyEvent?E.Actor>=0:E.Actor<0)) {ExpectedEventIndex=I;break;}
            }
            if(ExpectedEventIndex>=0&&(IsAttackAnimation(Spec.Expected)||Spec.Expected==AnimationId::Drink)) {
                const auto& Source=Combat.LastAnimations[static_cast<size_t>(ExpectedEventIndex)];
                for(int I=ExpectedEventIndex+1;I<static_cast<int>(Combat.LastAnimations.size());++I) {
                    const auto& Value=Combat.LastAnimations[static_cast<size_t>(I)];
                    if(IsAttackAnimation(Value.Type))break;
                    if(Value.Type==AnimationId::Hurt&&Value.Actor==Source.Actor&&Value.Target==Source.Target) {
                        ValueIndex=I;ValueTarget=Value.Target;InitialValue=Value.Target<0?InitialPlayerHP:InitialEnemyHP;ContactValue=FMath::Max(0.f,InitialValue-Value.Amount);break;
                    }
                    if(Spec.Expected==AnimationId::Drink&&(Value.Type==AnimationId::Heal||Value.Type==AnimationId::Resource)) {
                        ValueIndex=I;ValueTarget=Value.Type==AnimationId::Resource?-2:-1;InitialValue=ValueTarget==-2?InitialResource:InitialPlayerHP;
                        ContactValue=FMath::Min(InitialValue+Value.Amount,static_cast<float>(ValueTarget==-2?Combat.Player.MaxResource:Combat.Player.MaxHealth));break;
                    }
                }
            }
            for(const auto& E:Combat.LastAnimations) {
                const int Subject=AnimationPresentedActor(E);
                CombatAnimationContext Context;Context.Class=Combat.Class;Context.Player=Subject<0;Context.Ranged=Context.Player&&IsAttackAnimation(E.Type)&&E.Action==ActionId::RangedAttack;
                if(Subject>=0&&Subject<static_cast<int>(Combat.Enemies.size()))Context.Kind=Combat.Enemies[static_cast<size_t>(Subject)].Kind;
                const CombatClip Clip=GetCombatClip(E.Type,Context,ReducedMotion);
                auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("type"),UTF8_TO_TCHAR(AnimationName(E.Type)));Item->SetNumberField(TEXT("actor"),E.Actor);Item->SetNumberField(TEXT("target"),E.Target);Item->SetNumberField(TEXT("amount"),E.Amount);Item->SetNumberField(TEXT("duration"),AnimationDuration(E));
                Item->SetNumberField(TEXT("presentedActor"),Subject);Item->SetNumberField(TEXT("anticipationEnd"),Clip.AnticipationEnd);Item->SetNumberField(TEXT("approachEnd"),Clip.ApproachEnd);
                Item->SetNumberField(TEXT("release"),Clip.Release);Item->SetNumberField(TEXT("impact"),Clip.Impact);Item->SetNumberField(TEXT("impactEnd"),Clip.ImpactEnd);Item->SetNumberField(TEXT("recoveryEnd"),Clip.RecoveryEnd);Queue.Add(MakeShared<FJsonValueObject>(Item));
            }
            Phase=3;PhaseAt=SmokeTime;
        }else if(Phase==3) {
            const FCombatRenderWitness& Draw=CombatRenderWitness;
            if(Draw.EventIndex>=0&&Draw.Type==Spec.Expected&&(Spec.EnemyEvent?Draw.Actor>=0:Draw.Actor<0)) {
                RenderedPhases.Add(static_cast<int>(Draw.Phase));MaxTriangles=FMath::Max(MaxTriangles,Draw.TriangleCount);
                MaxTravel=FMath::Max(MaxTravel,Draw.Travel);MaxPoseBlend=FMath::Max(MaxPoseBlend,Draw.PoseBlend);
                RenderedHands.Add(FIntPoint(FMath::RoundToInt(Draw.HandX*10000),FMath::RoundToInt(Draw.HandY*10000)));
                RenderedHeads.Add(FIntPoint(FMath::RoundToInt(Draw.HeadX*10000),FMath::RoundToInt(Draw.HeadY*10000)));
                ++StageSamples;
                const float HumanScale=Draw.PlayerHeight/(Spec.Class==ClassId::Vampire?285.f:Spec.Class==ClassId::Werewolf?312.f:264.f);
                if(Spec.Enemy==EnemyKind::Boss)StageScaleCorrect&=Draw.BossArena&&Draw.PlayerHeight>=150&&Draw.PlayerHeight<=190&&Draw.BossHeight/Draw.OrdinaryHeight>2.4f&&Draw.BossHeight/Draw.OrdinaryHeight<2.55f&&Draw.PlayerHeight<Draw.BossHeight*.5f;
                else StageScaleCorrect&=!Draw.BossArena&&FMath::IsNearlyEqual(HumanScale,1.f,.001f);
                const bool BossAttacker=Draw.Actor>=0&&Combat.Enemies[static_cast<size_t>(Draw.Actor)].Kind==EnemyKind::Boss;
                const bool BossTarget=Draw.Target>=0&&Combat.Enemies[static_cast<size_t>(Draw.Target)].Kind==EnemyKind::Boss;
                StageScaleCorrect&=FMath::IsNearlyEqual(Draw.AttackScale,BossAttacker?1.f:HumanScale,.001f)&&FMath::IsNearlyEqual(Draw.TargetScale,BossTarget?1.f:HumanScale,.001f);
                if(Spec.Expected==AnimationId::UnarmedStrike&&Draw.Phase==CombatAnimationPhase::Impact) {
                    ++FistContactSamples;const float DX=FMath::Abs(Draw.PaintedFistX-Draw.FistTargetX),DY=FMath::Abs(Draw.PaintedFistY-Draw.FistTargetY);
                    MaxFistGapX=FMath::Max(MaxFistGapX,DX);MaxFistGapY=FMath::Max(MaxFistGapY,DY);
                    FistContactCorrect&=Draw.PaintedFist&&DX<75&&DY<60;
                }
                if(IsAttackAnimation(Spec.Expected)&&Draw.Phase==CombatAnimationPhase::Impact) {
                    const float FromError=FVector2D::Distance(FVector2D(Draw.EffectFromX,Draw.EffectFromY),FVector2D(Draw.MaterialX,Draw.MaterialY));
                    const bool Slam=Spec.Expected==AnimationId::BossSlam;
                    const FVector2D EffectDestination(Slam?Draw.GroundContactX:Draw.ContactTargetX,Slam?Draw.GroundContactY:Draw.ContactTargetY);
                    const float ToError=FVector2D::Distance(FVector2D(Draw.EffectToX,Draw.EffectToY),EffectDestination);
                    MaxEffectAnchorError=FMath::Max(MaxEffectAnchorError,FMath::Max(FromError,ToError));EffectAnchorsCorrect&=FromError<.1f&&ToError<.1f;
                    CombatAnimationContext Context{Combat.Class,Spec.Enemy,!Spec.EnemyEvent,Spec.Action==ActionId::RangedAttack};
                    if(Slam){++SlamGroundSamples;if(Draw.BloodParticleCount>0)++SlamBloodSamples;
                        SlamGroundCorrect&=SmokeCheckSlamGroundDraw(Draw,Context,Spec.Reduced,MaxSlamGroundError);}
                    const auto Paint=FindCombatPaintedAnchor(Spec.Expected,Context,Head);
                    const auto* AuthoredBank=FindAuthoredBank(Spec.Expected,Context,Context.Player&&Combat.Unarmed&&!Context.Ranged,Context.Player?Head:0);
                    if(IsMeleeAnimation(Spec.Expected,Context)&&(Paint.Valid()||AuthoredBank)) {
                        ++PaintedContactSamples;const int PaintedCell=Context.Player?Paint.Cell:Paint.Cell/4;
                        const auto Selected=AuthoredBank?SelectAuthoredFrame(*AuthoredBank,Draw.Progress):AuthoredSelection{};
                        const bool MaterialFrame=AuthoredBank?(Draw.Authored&&Selected&&Draw.AuthoredFrameIndex==static_cast<int>(Selected.Index)&&Draw.AuthoredWeaponContact):Draw.Cell==PaintedCell;
                        PaintedContactCorrect&=Draw.PaintedContact&&MaterialFrame&&FMath::Abs(Draw.MaterialX-Draw.ContactTargetX)<5.f&&FMath::Abs(Draw.MaterialY-Draw.ContactTargetY)<5.f;
                        PaintedContactCorrect&=Draw.TargetHeight>0&&FMath::Abs(Draw.MaterialX-Draw.TargetFootX)<Draw.TargetHeight*.4f&&Draw.MaterialY<Draw.TargetFootY-Draw.TargetHeight*.2f&&Draw.MaterialY>Draw.TargetFootY-Draw.TargetHeight*1.02f;
                    }
                    if(Spec.Expected==AnimationId::BossFist) {
                        ++BossContactSamples;const float DX=FMath::Abs(Draw.MaterialX-Draw.ContactTargetX),DY=FMath::Abs(Draw.MaterialY-Draw.ContactTargetY);
                        MaxBossContactGapX=FMath::Max(MaxBossContactGapX,DX);MaxBossContactGapY=FMath::Max(MaxBossContactGapY,DY);
                        BossContactCorrect&=Draw.PaintedContact&&(AuthoredBank?Draw.Authored&&Draw.AuthoredWeaponContact:Draw.Cell==1)&&Draw.Target<0&&DX<5.f&&DY<5.f;
                        BossBodyCorrect&=Draw.TargetHeight>0&&FMath::Abs(Draw.MaterialX-Draw.TargetFootX)<Draw.TargetHeight*.30f&&Draw.MaterialY<Draw.TargetFootY-Draw.TargetHeight*.55f&&Draw.MaterialY>Draw.TargetFootY-Draw.TargetHeight*.86f;
                        if(Draw.BloodParticleCount>0) {
                            ++BossBloodSamples;const float Error=FVector2D::Distance(FVector2D(Draw.BloodOriginX,Draw.BloodOriginY),FVector2D(Draw.ContactTargetX,Draw.ContactTargetY));
                            MaxBloodAnchorError=FMath::Max(MaxBloodAnchorError,Error);
                            BloodAnchorsCorrect&=Error<.1f&&FMath::Abs(Draw.BloodGroundY-Draw.TargetFootY)<.1f;
                        }
                    }
                }
            }
            MaxBloodParticles=FMath::Max(MaxBloodParticles,Draw.BloodParticleCount);MaxBloodStains=FMath::Max(MaxBloodStains,Draw.BloodStainCount);
            if(ValueIndex>=0) {
                const float Actual=ValueTarget==-2?DisplayResource:ValueTarget<0?DisplayHP:EnemyDisplayHP[ValueTarget];
                if(AnimationIndex==ExpectedEventIndex) {
                    const auto& Source=Combat.LastAnimations[static_cast<size_t>(ExpectedEventIndex)];CombatAnimationContext Context;Context.Class=Combat.Class;Context.Player=Source.Actor<0;Context.Kind=Spec.Enemy;Context.Ranged=Context.Player&&Source.Action==ActionId::RangedAttack;
                    const CombatClip Clip=GetCombatClip(Source.Type,Context,ReducedMotion);
                    if(AnimationTime<Clip.Impact*Clip.Duration) {++BeforeValueSamples;BeforeValueCorrect&=FMath::IsNearlyEqual(Actual,InitialValue,.01f);}
                    else {++AfterValueSamples;AfterValueCorrect&=FMath::IsNearlyEqual(Actual,ContactValue,.01f);}
                }
                if(AnimationIndex==ValueIndex) {++FollowingValueSamples;FollowingValueCorrect&=FMath::IsNearlyEqual(Actual,ContactValue,.01f);}
            }
            if(AnimationIndex>=0) {
                Visited.Add(AnimationIndex);const auto& E=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
                if(E.Type==Spec.Expected&&(Spec.EnemyEvent?E.Actor>=0:E.Actor<0)) {
                    SampledPhases.Add(static_cast<int>(SampleReviewStage(E,AnimationTime).Phase));
                }
            }
            else {SmokeCheck(Combat.Round==1,FString(Spec.Id)+TEXT(": entire playback preserves one-action turn count"));SmokeCheck(Visited.Num()==static_cast<int>(Combat.LastAnimations.size()),FString(Spec.Id)+TEXT(": every queued event plays across actual engine ticks"));Phase=4;PhaseAt=SmokeTime;}
        }else if(Phase==4&&SmokeTime-PhaseAt>.30f) {
            MaxBloodParticles=FMath::Max(MaxBloodParticles,CombatRenderWitness.BloodParticleCount);MaxBloodStains=FMath::Max(MaxBloodStains,CombatRenderWitness.BloodStainCount);
            SmokeCheck(Frames.Num()>=6,FString(Spec.Id)+TEXT(": temporal capture includes multiple real frames"));
            int PresentedSubjectSamples=0,AuthoredReactionSamples=0,SettledDeathSamples=0;bool PresentedSubjectsCorrect=true,AuthoredReactionsCorrect=true,SettledDeathCorrect=true;
            for(const auto& Value:Frames) {
                const TSharedPtr<FJsonObject>* Capture=nullptr;const TSharedPtr<FJsonObject>* Witness=nullptr;
                if(!Value->AsObject()->TryGetObjectField(TEXT("capturedDraw"),Capture)||!(*Capture)->TryGetObjectField(TEXT("renderWitness"),Witness)) {PresentedSubjectsCorrect=false;continue;}
                const auto& Draw=*Witness;const int Index=Draw->GetIntegerField(TEXT("eventIndex"));
                if(Index<0)continue;
                if(Index>=static_cast<int>(Combat.LastAnimations.size())){PresentedSubjectsCorrect=false;continue;}
                const auto& Source=Combat.LastAnimations[static_cast<size_t>(Index)];++PresentedSubjectSamples;
                PresentedSubjectsCorrect&=(*Capture)->GetBoolField(TEXT("sameRequestedDraw"))
                    &&Draw->GetIntegerField(TEXT("actor"))==Source.Actor&&Draw->GetIntegerField(TEXT("target"))==Source.Target
                    &&Draw->GetIntegerField(TEXT("presentedActor"))==AnimationPresentedActor(Source);
                const int Subject=AnimationPresentedActor(Source);
                CombatAnimationContext SubjectContext{Spec.Class,Subject>=0?Combat.Enemies[static_cast<size_t>(Subject)].Kind:EnemyKind::Guard,Subject<0,false};
                if(Source.Type==AnimationId::Hurt||Source.Type==AnimationId::Bleed||Source.Type==AnimationId::Death) {
                    if(const auto* ReactionBank=FindAuthoredBank(Source.Type,SubjectContext,SubjectContext.Player&&Combat.Unarmed,SubjectContext.Player?Head:0)) {
                        ++AuthoredReactionSamples;
                        const auto Selection=SelectAuthoredFrame(*ReactionBank,static_cast<float>(Draw->GetNumberField(TEXT("progress"))));
                        AuthoredReactionsCorrect&=Selection&&Draw->GetBoolField(TEXT("authored"))&&Draw->GetStringField(TEXT("authoredTexture"))==UTF8_TO_TCHAR(ReactionBank->TextureName)
                            &&Draw->GetIntegerField(TEXT("authoredFrameIndex"))==static_cast<int>(Selection.Index)&&Draw->GetIntegerField(TEXT("authoredBodyTriangles"))==2;
                    }
                }
                if(Spec.Variant==6&&Index>ExpectedEventIndex)for(const auto& ActorValue:(*Capture)->GetArrayField(TEXT("actors"))) {
                    const auto Actor=ActorValue->AsObject();if(Actor->GetStringField(TEXT("id"))!=TEXT("combat_enemy_0"))continue;
                    ++SettledDeathSamples;SettledDeathCorrect&=Actor->GetBoolField(TEXT("authored"))&&Actor->GetStringField(TEXT("state"))==TEXT("Downed")
                        &&Actor->GetStringField(TEXT("sheet"))==TEXT("guard_death_action_atlas")&&Actor->GetIntegerField(TEXT("cell"))==7;
                }
            }
            SmokeCheck(PresentedSubjectSamples>0&&PresentedSubjectsCorrect,FString(Spec.Id)+TEXT(": exact PNG reaction draws present the victim while retaining the original damage source"));
            if(AuthoredReactionSamples>0)SmokeCheck(AuthoredReactionsCorrect,FString(Spec.Id)+TEXT(": registered reactions draw the victim's actual complete authored frame"));
            if(Spec.Variant==6)SmokeCheck(SettledDeathSamples>0&&SettledDeathCorrect,FString(Spec.Id)+TEXT(": subsequent victory frames retain the actual final painted corpse"));
            TSharedPtr<FJsonObject> HeldReview;
            const bool Drinking=Spec.Expected==AnimationId::Drink;
            const bool RangedHeld=Spec.Action==ActionId::RangedAttack&&!Spec.EnemyEvent;
            CombatAnimationContext AuthoredContext{Spec.Class,Spec.Enemy,!Spec.EnemyEvent,Spec.Action==ActionId::RangedAttack};
            const auto* AuthoredBank=FindAuthoredBank(Spec.Expected,AuthoredContext,AuthoredContext.Player&&Combat.Unarmed&&!AuthoredContext.Ranged,AuthoredContext.Player?Head:0);
            if(Drinking&&DrinkSubset)SmokeCheck(AuthoredBank!=nullptr,FString(Spec.Id)+TEXT(": authored Drink review requires a measured exact-head source bank"));
            if(Drinking&&AuthoredBank)HeldReview=SmokeCheckAuthoredDrink(Frames,FString(Spec.Id),AuthoredContext,Combat.Unarmed,Spec.Reduced,Spec.Action,Head);
            if((Drinking||RangedHeld)&&!AuthoredBank) {
                // Read the post-screenshot witness, never the previous Tick's
                // geometry. These are the actual item vertices in each PNG.
                int HeldSamples=0,LipSamples=0,LaunchSamples=0;
                bool GeometryValid=true,LipValid=true,LaunchValid=true;
                double MaxGripError=0,MaxLipError=0,MaxLaunchError=0,MaxSupportError=0,ClosestSupportError=MAX_dbl;
                double MaxRaise=0,MaxDraw=0;
                CombatAnimationContext Context{Spec.Class,Spec.Enemy,true,RangedHeld};
                const CombatClip Clip=GetCombatClip(Spec.Expected,Context,Spec.Reduced);
                const auto Kind=Drinking?(Spec.Action==ActionId::ResourceTonic?CombatHeldPropKind::ResourceBottle:CombatHeldPropKind::HealingBottle)
                    :Spec.Class==ClassId::Vampire?CombatHeldPropKind::Bow:Spec.Class==ClassId::Werewolf?CombatHeldPropKind::Crossbow:CombatHeldPropKind::Focus;
                for(const auto& Value:Frames) {
                    const auto Frame=Value->AsObject();const TSharedPtr<FJsonObject>* Capture=nullptr;const TSharedPtr<FJsonObject>* Witness=nullptr;
                    if(!Frame->TryGetObjectField(TEXT("capturedDraw"),Capture)||!(*Capture)->TryGetObjectField(TEXT("renderWitness"),Witness)) {GeometryValid=false;continue;}
                    const auto& Draw=*Witness;
                    if(Draw->GetStringField(TEXT("type"))!=UTF8_TO_TCHAR(AnimationName(Spec.Expected))||Draw->GetNumberField(TEXT("actor"))>=0)continue;
                    const double Progress=Draw->GetNumberField(TEXT("progress"));
                    if(Progress<=.02||Progress>=.98)continue;
                    ++HeldSamples;
                    auto Distance=[&](const TCHAR* AX,const TCHAR* AY,const TCHAR* BX,const TCHAR* BY) {
                        const double X=Draw->GetNumberField(AX)-Draw->GetNumberField(BX),Y=Draw->GetNumberField(AY)-Draw->GetNumberField(BY);
                        return FMath::Sqrt(X*X+Y*Y);
                    };
                    const double GripError=Distance(TEXT("heldGripX"),TEXT("heldGripY"),TEXT("heldHandX"),TEXT("heldHandY"));
                    MaxGripError=FMath::Max(MaxGripError,GripError);
                    const bool FocusItem=Kind==CombatHeldPropKind::Focus;
                    GeometryValid&=Draw->GetBoolField(TEXT("heldPose"))&&Draw->GetIntegerField(TEXT("heldKind"))==static_cast<int>(Kind)
                        &&!Draw->GetStringField(TEXT("heldBodyAtlas")).IsEmpty()&&Draw->GetIntegerField(TEXT("triangles"))>24&&FMath::IsFinite(GripError)&&GripError<1;
                    GeometryValid&=FocusItem?!Draw->GetBoolField(TEXT("heldItem")):(Draw->GetBoolField(TEXT("heldItem"))&&Draw->GetIntegerField(TEXT("heldTriangles"))>=2);
                    MaxRaise=FMath::Max(MaxRaise,Draw->GetNumberField(TEXT("heldRaise")));MaxDraw=FMath::Max(MaxDraw,Draw->GetNumberField(TEXT("heldDraw")));
                    if(Drinking) {
                        GeometryValid&=Draw->GetIntegerField(TEXT("heldCell"))==(Spec.Action==ActionId::ResourceTonic?6:5);
                        if(Progress>=Clip.Impact&&Progress<=Clip.ImpactEnd) {
                            ++LipSamples;const double Error=Distance(TEXT("heldTipX"),TEXT("heldTipY"),TEXT("heldMouthX"),TEXT("heldMouthY"));
                            MaxLipError=FMath::Max(MaxLipError,Error);LipValid&=FMath::IsFinite(Error)&&Error<1&&Draw->GetNumberField(TEXT("heldRaise"))>.98;
                        }
                    } else {
                        if(!FocusItem) {
                            const double Error=Distance(TEXT("heldSupportX"),TEXT("heldSupportY"),TEXT("heldSupportHandX"),TEXT("heldSupportHandY"));
                            MaxSupportError=FMath::Max(MaxSupportError,Error);ClosestSupportError=FMath::Min(ClosestSupportError,Error);
                            if(Kind==CombatHeldPropKind::Crossbow)GeometryValid&=FMath::IsFinite(Error)&&Error<1;
                        }
                        if(Progress>=Clip.Release&&Progress<=Clip.ImpactEnd) {
                            ++LaunchSamples;const double Error=Distance(TEXT("heldLaunchX"),TEXT("heldLaunchY"),TEXT("effectFromX"),TEXT("effectFromY"));
                            MaxLaunchError=FMath::Max(MaxLaunchError,Error);LaunchValid&=FMath::IsFinite(Error)&&Error<.1;
                            if(FocusItem)LaunchValid&=Distance(TEXT("heldLaunchX"),TEXT("heldLaunchY"),TEXT("heldSupportX"),TEXT("heldSupportY"))<.1;
                        }
                    }
                }
                SmokeCheck(HeldSamples>0&&GeometryValid,FString(Spec.Id)+TEXT(": exact captured draws retain the actual held material at its painted hand"));
                if(Drinking)SmokeCheck(LipSamples>0&&LipValid&&MaxRaise>.98,FString(Spec.Id)+TEXT(": actual bottle neck reaches the selected head mouth throughout captured drinking contact"));
                else {
                    SmokeCheck(LaunchSamples>0&&LaunchValid,FString(Spec.Id)+TEXT(": actual ranged effect launches from the rendered weapon or painted staff focus"));
                    if(Kind==CombatHeldPropKind::Bow)SmokeCheck(MaxDraw>.85&&ClosestSupportError<8,FString(Spec.Id)+TEXT(": captured painted bow string is pulled to the rear hand around release"));
                }
                HeldReview=MakeShared<FJsonObject>();HeldReview->SetBoolField(TEXT("exactCapturedDraw"),true);HeldReview->SetNumberField(TEXT("samples"),HeldSamples);HeldReview->SetNumberField(TEXT("kind"),static_cast<int>(Kind));
                HeldReview->SetNumberField(TEXT("maxGripError"),MaxGripError);HeldReview->SetNumberField(TEXT("lipContactSamples"),LipSamples);HeldReview->SetNumberField(TEXT("maxLipError"),MaxLipError);
                HeldReview->SetNumberField(TEXT("launchSamples"),LaunchSamples);HeldReview->SetNumberField(TEXT("maxLaunchError"),MaxLaunchError);HeldReview->SetNumberField(TEXT("maxRaise"),MaxRaise);HeldReview->SetNumberField(TEXT("maxDraw"),MaxDraw);
                if(!Drinking&&Kind!=CombatHeldPropKind::Focus) {HeldReview->SetNumberField(TEXT("maxSupportError"),MaxSupportError);HeldReview->SetNumberField(TEXT("closestSupportError"),ClosestSupportError);}
            }
            TSharedPtr<FJsonObject> AuthoredReview;
            if(AuthoredBank) {
                int Samples=0,ContactSamples=0,LaunchSamples=0;bool Exact=true,ContactValid=true,LaunchValid=true;TSet<int> DiscreteFrames;
                float MaxRigidError=0,MaxLaunchError=0;
                const CombatClip AuthoredClip=GetCombatClip(Spec.Expected,AuthoredContext,Spec.Reduced);
                for(const auto& Value:Frames) {
                    const auto Frame=Value->AsObject();const TSharedPtr<FJsonObject>* Capture=nullptr;const TSharedPtr<FJsonObject>* Witness=nullptr;
                    if(!Frame->TryGetObjectField(TEXT("capturedDraw"),Capture)||!(*Capture)->TryGetObjectField(TEXT("renderWitness"),Witness)){Exact=false;continue;}
                    const auto& W=*Witness;
                    if(W->GetStringField(TEXT("type"))!=UTF8_TO_TCHAR(AnimationName(Spec.Expected))||(W->GetIntegerField(TEXT("actor"))<0)==Spec.EnemyEvent)continue;
                    ++Samples;const float Progress=static_cast<float>(W->GetNumberField(TEXT("progress")));
                    const auto Selected=SelectAuthoredFrame(*AuthoredBank,Progress);if(!Selected){Exact=false;continue;}
                    const int Index=W->GetIntegerField(TEXT("authoredFrameIndex"));DiscreteFrames.Add(Index);
                    Exact&=(*Capture)->GetBoolField(TEXT("sameRequestedDraw"))&&W->GetBoolField(TEXT("authored"))&&W->GetBoolField(TEXT("authoredZeroDeformation"))&&W->GetBoolField(TEXT("authoredZeroBlend"));
                    Exact&=W->GetStringField(TEXT("authoredTexture"))==UTF8_TO_TCHAR(AuthoredBank->TextureName)&&W->GetStringField(TEXT("authoredBankName"))==UTF8_TO_TCHAR(AuthoredBankKey(*AuthoredBank))&&Index==static_cast<int>(Selected.Index)
                        &&W->GetIntegerField(TEXT("authoredBodyTriangles"))==2*static_cast<int>(AuthoredSourcePatchCount(*Selected.Frame))&&W->GetNumberField(TEXT("sampledPoseBlend"))==0&&W->GetIntegerField(TEXT("cell"))==W->GetIntegerField(TEXT("nextCell"));
                    const bool Mirrored=AuthoredCombatMirrored(*AuthoredBank);Exact&=W->GetBoolField(TEXT("authoredMirrored"))==Mirrored;
                    Exact&=FMath::Abs(W->GetNumberField(TEXT("authoredSelectedStart"))-Selected.StartFraction)<.0001&&FMath::Abs(W->GetNumberField(TEXT("authoredSelectedEnd"))-Selected.EndFraction)<.0001;
                    const bool Retain=AuthoredRetainsSourceHead(*AuthoredBank,AuthoredContext.Player?Head:0);
                    Exact&=W->GetBoolField(TEXT("authoredRetainedHead"))==Retain&&W->GetIntegerField(TEXT("authoredHeadTriangles"))==(Retain?0:2);
                    const float X=static_cast<float>(W->GetNumberField(TEXT("authoredFootX"))),Y=static_cast<float>(W->GetNumberField(TEXT("authoredFootY"))),Height=static_cast<float>(W->GetNumberField(TEXT("authoredHeight")));
                    const auto Neck=AuthoredBodyPoint(*Selected.Frame,Selected.Frame->Appearance.NeckX,Selected.Frame->Appearance.NeckY,X,Y,Height,1.f,Mirrored);
                    float Error=FMath::Max(FMath::Abs(Neck.X-static_cast<float>(W->GetNumberField(TEXT("authoredNeckX")))),FMath::Abs(Neck.Y-static_cast<float>(W->GetNumberField(TEXT("authoredNeckY")))));
                    Error=FMath::Max(Error,static_cast<float>(FMath::Abs(W->GetNumberField(TEXT("authoredHeadJointX"))-W->GetNumberField(TEXT("authoredNeckX")))));
                    Error=FMath::Max(Error,static_cast<float>(FMath::Abs(W->GetNumberField(TEXT("authoredHeadJointY"))-W->GetNumberField(TEXT("authoredNeckY")))));
                    if(Selected.Frame->HasWeaponContact) {
                        const auto Weapon=AuthoredBodyPoint(*Selected.Frame,Selected.Frame->WeaponContact.X,Selected.Frame->WeaponContact.Y,X,Y,Height,1.f,Mirrored);
                        Error=FMath::Max(Error,FMath::Max(FMath::Abs(Weapon.X-static_cast<float>(W->GetNumberField(TEXT("authoredWeaponX")))),FMath::Abs(Weapon.Y-static_cast<float>(W->GetNumberField(TEXT("authoredWeaponY"))))));
                    }
                    MaxRigidError=FMath::Max(MaxRigidError,Error);Exact&=FMath::IsFinite(Error)&&Error<.01f&&Height>0;
                    if(IsMeleeAnimation(Spec.Expected,AuthoredContext)&&W->GetStringField(TEXT("phase"))==TEXT("impact")) {
                        ++ContactSamples;const float PX=static_cast<float>(W->GetNumberField(TEXT("authoredWeaponX"))),PY=static_cast<float>(W->GetNumberField(TEXT("authoredWeaponY")));
                        const float TargetHeight=static_cast<float>(W->GetNumberField(TEXT("targetHeight"))),TargetX=static_cast<float>(W->GetNumberField(TEXT("targetFootX"))),TargetY=static_cast<float>(W->GetNumberField(TEXT("targetFootY")));
                        ContactValid&=W->GetBoolField(TEXT("authoredWeaponContact"))&&W->GetBoolField(TEXT("paintedContact"))
                            &&FMath::Abs(PX-static_cast<float>(W->GetNumberField(TEXT("contactTargetX"))))<5&&FMath::Abs(PY-static_cast<float>(W->GetNumberField(TEXT("contactTargetY"))))<5;
                        ContactValid&=TargetHeight>0&&FMath::Abs(PX-TargetX)<TargetHeight*.4f&&PY<TargetY-TargetHeight*.2f&&PY>TargetY-TargetHeight*1.02f;
                    }
                    if(RangedHeld&&Progress>=AuthoredClip.Release&&Progress<=AuthoredClip.ImpactEnd) {
                        ++LaunchSamples;
                        const float DX=static_cast<float>(W->GetNumberField(TEXT("authoredWeaponX"))-W->GetNumberField(TEXT("effectFromX")));
                        const float DY=static_cast<float>(W->GetNumberField(TEXT("authoredWeaponY"))-W->GetNumberField(TEXT("effectFromY")));
                        const float LaunchError=FMath::Sqrt(DX*DX+DY*DY);MaxLaunchError=FMath::Max(MaxLaunchError,LaunchError);
                        LaunchValid&=Selected.Frame->HasWeaponContact&&W->GetBoolField(TEXT("authoredWeaponContact"))
                            &&!W->GetBoolField(TEXT("heldItem"))&&!W->GetBoolField(TEXT("heldPose"))&&FMath::IsFinite(LaunchError)&&LaunchError<.1f;
                    }
                }
                SmokeCheck(Samples>=6&&DiscreteFrames.Num()>=FMath::Min(4,static_cast<int>(AuthoredBank->Count))&&Exact,FString(Spec.Id)+TEXT(": exact PNG draws select complete painted frames with rigid bodies and anchored heads, without deformation or blending"));
                if(IsMeleeAnimation(Spec.Expected,AuthoredContext))SmokeCheck(ContactSamples>0&&ContactValid,FString(Spec.Id)+TEXT(": exact authored contact frames put the genuinely painted weapon inside the target body"));
                if(RangedHeld)SmokeCheck(LaunchSamples>0&&LaunchValid,FString(Spec.Id)+TEXT(": the actual ranged effect launches from the complete painted weapon without a separate held overlay"));
                AuthoredReview=MakeShared<FJsonObject>();AuthoredReview->SetBoolField(TEXT("exactCapturedDraw"),true);AuthoredReview->SetStringField(TEXT("texture"),UTF8_TO_TCHAR(AuthoredBank->TextureName));
                AuthoredReview->SetNumberField(TEXT("samples"),Samples);AuthoredReview->SetNumberField(TEXT("distinctFrames"),DiscreteFrames.Num());AuthoredReview->SetNumberField(TEXT("contactSamples"),ContactSamples);AuthoredReview->SetNumberField(TEXT("maxRigidTransformError"),MaxRigidError);
                AuthoredReview->SetBoolField(TEXT("structuralPassed"),Exact&&Samples>=6);AuthoredReview->SetBoolField(TEXT("contactPassed"),ContactValid&&(!IsMeleeAnimation(Spec.Expected,AuthoredContext)||ContactSamples>0));
                if(RangedHeld){AuthoredReview->SetNumberField(TEXT("launchSamples"),LaunchSamples);AuthoredReview->SetNumberField(TEXT("maxLaunchError"),MaxLaunchError);AuthoredReview->SetBoolField(TEXT("launchPassed"),LaunchSamples>0&&LaunchValid);}
            }
            TSharedPtr<FJsonObject> CompleteFallbackReview;
            if(IsAttackAnimation(Spec.Expected)) {
                SmokeCheck(SampledPhases.Contains(static_cast<int>(CombatAnimationPhase::Anticipation))&&SampledPhases.Contains(static_cast<int>(CombatAnimationPhase::Impact))&&SampledPhases.Contains(static_cast<int>(CombatAnimationPhase::Recovery)),FString(Spec.Id)+TEXT(": natural clock visits anticipation, contact and recovery"));
                SmokeCheck(RenderedPhases.Contains(static_cast<int>(CombatAnimationPhase::Anticipation))&&RenderedPhases.Contains(static_cast<int>(CombatAnimationPhase::Impact))&&RenderedPhases.Contains(static_cast<int>(CombatAnimationPhase::Recovery)),FString(Spec.Id)+TEXT(": actual renderer displays anticipation, contact and recovery"));
                if(!AuthoredBank){
                    const auto* Complete=Spec.EnemyEvent?nullptr:FindCompletePlayerBody(Spec.Class,Head,Combat.Unarmed);
                    if(Complete){
                        int Samples=0;bool Exact=true;TSet<int> SourceKeys;
                        for(const auto& Value:Frames){
                            const auto Frame=Value->AsObject();const TSharedPtr<FJsonObject>* Capture=nullptr;const TSharedPtr<FJsonObject>* Witness=nullptr;
                            if(!Frame->TryGetObjectField(TEXT("capturedDraw"),Capture)||!(*Capture)->TryGetObjectField(TEXT("renderWitness"),Witness))continue;
                            const auto& W=*Witness;if(W->GetStringField(TEXT("type"))!=UTF8_TO_TCHAR(AnimationName(Spec.Expected))||W->GetIntegerField(TEXT("actor"))>=0)continue;
                            ++Samples;const int Key=W->GetIntegerField(TEXT("authoredFrameIndex"));const bool InRange=Key>=0&&Key<static_cast<int>(Complete->Count);if(InRange)SourceKeys.Add(Key);
                            Exact&=InRange&&(*Capture)->GetBoolField(TEXT("sameRequestedDraw"))&&W->GetBoolField(TEXT("authored"))&&W->GetBoolField(TEXT("authoredZeroDeformation"))&&W->GetBoolField(TEXT("authoredZeroBlend"))
                                &&W->GetStringField(TEXT("authoredBankName"))==UTF8_TO_TCHAR(AuthoredBankKey(*Complete))&&W->GetStringField(TEXT("authoredTexture"))==UTF8_TO_TCHAR(Complete->TextureName)
                                &&W->GetBoolField(TEXT("authoredRetainedHead"))&&W->GetIntegerField(TEXT("authoredHeadTriangles"))==0&&W->GetIntegerField(TEXT("authoredBankHeadVariant"))==Head
                                &&W->GetIntegerField(TEXT("authoredBodyTriangles"))==2*static_cast<int>(AuthoredSourcePatchCount(Complete->Frames[InRange?Key:0]));
                        }
                        SmokeCheck(Exact&&Samples>=6&&SourceKeys.Num()>=2,FString(Spec.Id)+TEXT(": captured fallback retains the exact connected full-body source and displays changing rigid painted keys"));
                        CompleteFallbackReview=MakeShared<FJsonObject>();CompleteFallbackReview->SetStringField(TEXT("bankName"),UTF8_TO_TCHAR(AuthoredBankKey(*Complete)));CompleteFallbackReview->SetNumberField(TEXT("samples"),Samples);CompleteFallbackReview->SetNumberField(TEXT("distinctSourceKeys"),SourceKeys.Num());
                        CompleteFallbackReview->SetBoolField(TEXT("structuralPassed"),Exact&&Samples>=6&&SourceKeys.Num()>=2);CompleteFallbackReview->SetBoolField(TEXT("actionSpecificAuthoredSequence"),false);CompleteFallbackReview->SetBoolField(TEXT("temporalVisualAcceptance"),false);
                        CompleteFallbackReview->SetStringField(TEXT("coverageGap"),TEXT("Connected complete-body legacy keys are retained, but this skill still needs its own newly authored action sequence and native temporal visual review."));
                    }else SmokeCheck(MaxTriangles>24&&RenderedHands.Num()>3&&RenderedHeads.Num()>3,FString(Spec.Id)+TEXT(": actual mesh renders independent hand and head motion"));
                }
                CombatAnimationContext Context;Context.Class=Spec.Class;Context.Player=!Spec.EnemyEvent;Context.Kind=Spec.Enemy;Context.Ranged=Spec.Action==ActionId::RangedAttack;
                if(IsMeleeAnimation(Spec.Expected,Context))SmokeCheck(MaxTravel>.7f,FString(Spec.Id)+TEXT(": melee actor visibly reaches contact range"));
            }
            if(Spec.Expected==AnimationId::UnarmedStrike)SmokeCheck(FistContactSamples>0&&FistContactCorrect,FString(Spec.Id)+TEXT(": actual painted knuckles reach the opponent torso throughout rendered contact"));
            SmokeCheck(StageSamples>0&&StageScaleCorrect,FString(Spec.Id)+TEXT(": actual renderer keeps class sizes and attacker/target transforms coherent in this arena"));
            if(IsAttackAnimation(Spec.Expected))SmokeCheck(EffectAnchorsCorrect,FString(Spec.Id)+TEXT(": rendered attack effects share the painted material launch and correct surface-contact anchors"));
            if(Spec.Expected==AnimationId::BossSlam)SmokeCheck(SlamGroundSamples>0&&SlamBloodSamples>0&&SlamGroundCorrect,
                FString(Spec.Id)+TEXT(": exact authored knuckle lands at grounded stone effects while damage blood retains the independent victim torso anchor"));
            CombatAnimationContext ContactContext{Combat.Class,Spec.Enemy,!Spec.EnemyEvent,Spec.Action==ActionId::RangedAttack};
            if(IsMeleeAnimation(Spec.Expected,ContactContext)&&(FindCombatPaintedAnchor(Spec.Expected,ContactContext,Head).Valid()||AuthoredBank))SmokeCheck(PaintedContactSamples>0&&PaintedContactCorrect,FString(Spec.Id)+TEXT(": the rendered material-bearing pose reaches the actual target body during contact"));
            if(Spec.Expected==AnimationId::BossFist) {
                SmokeCheck(BossContactSamples>0&&BossContactCorrect,FString(Spec.Id)+TEXT(": actual painted boss knuckles meet the target throughout contact"));
                SmokeCheck(BossContactSamples>0&&BossBodyCorrect,FString(Spec.Id)+TEXT(": boss contact lies inside the rendered player upper torso bounds"));
                SmokeCheck(BossBloodSamples>0&&BloodAnchorsCorrect,FString(Spec.Id)+TEXT(": actual blood originates at body contact and lands on the rendered floor"));
            }
            if(ValueIndex>=0) {
                SmokeCheck(BeforeValueSamples>0&&BeforeValueCorrect,FString(Spec.Id)+TEXT(": rendered health/resource stays unchanged before contact"));
                SmokeCheck(AfterValueSamples>0&&AfterValueCorrect,FString(Spec.Id)+TEXT(": health/resource value changes at the actual impact marker"));
                SmokeCheck(FollowingValueSamples>0&&FollowingValueCorrect,FString(Spec.Id)+TEXT(": later value event cannot apply damage or healing twice"));
                if(Combat.LastAnimations[static_cast<size_t>(ValueIndex)].Type==AnimationId::Hurt)SmokeCheck(MaxBloodParticles>0&&MaxBloodStains>0,FString(Spec.Id)+TEXT(": actual damage renders airborne blood and settled floor stains"));
            }
            auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("id"),Spec.Id);Item->SetStringField(TEXT("class"),UTF8_TO_TCHAR(ClassName(Spec.Class)));Item->SetStringField(TEXT("action"),UTF8_TO_TCHAR(ActionName(Spec.Action)));Item->SetNumberField(TEXT("area"),Area);Item->SetNumberField(TEXT("timelineStart"),CaseAt-RecordingAt);Item->SetNumberField(TEXT("timelineEnd"),SmokeTime-RecordingAt);
            if(HeldReview.IsValid())Item->SetObjectField(TEXT("heldItemReview"),HeldReview);
            if(AuthoredReview.IsValid())Item->SetObjectField(TEXT("authoredFrameReview"),AuthoredReview);
            if(CompleteFallbackReview.IsValid())Item->SetObjectField(TEXT("completeBodyFallbackReview"),CompleteFallbackReview);
            auto Subjects=MakeShared<FJsonObject>();Subjects->SetNumberField(TEXT("samples"),PresentedSubjectSamples);Subjects->SetBoolField(TEXT("passed"),PresentedSubjectSamples>0&&PresentedSubjectsCorrect);Item->SetObjectField(TEXT("presentedSubjectReview"),Subjects);
            Subjects->SetNumberField(TEXT("authoredReactionSamples"),AuthoredReactionSamples);Subjects->SetBoolField(TEXT("authoredReactionsCorrect"),AuthoredReactionsCorrect);
            Subjects->SetNumberField(TEXT("settledDeathSamples"),SettledDeathSamples);Subjects->SetBoolField(TEXT("settledDeathCorrect"),SettledDeathCorrect);
            Item->SetStringField(TEXT("expectedAnimation"),UTF8_TO_TCHAR(AnimationName(Spec.Expected)));Item->SetBoolField(TEXT("enemyEvent"),Spec.EnemyEvent);Item->SetArrayField(TEXT("queue"),Queue);Item->SetArrayField(TEXT("frames"),Frames);
            Item->SetBoolField(TEXT("unarmed"),Combat.Unarmed);Item->SetBoolField(TEXT("naturalOpeningDialogue"),Spec.OpeningDialogue);Item->SetBoolField(TEXT("reducedMotion"),Spec.Reduced);
            if(Spec.Expected==AnimationId::UnarmedStrike) {Item->SetNumberField(TEXT("paintedFistContactSamples"),FistContactSamples);Item->SetNumberField(TEXT("maxPaintedFistGapX"),MaxFistGapX);Item->SetNumberField(TEXT("maxPaintedFistGapY"),MaxFistGapY);}
            Item->SetNumberField(TEXT("stageSamples"),StageSamples);Item->SetNumberField(TEXT("maxEffectAnchorError"),MaxEffectAnchorError);
            if(Spec.Expected==AnimationId::BossSlam){Item->SetNumberField(TEXT("slamGroundSamples"),SlamGroundSamples);Item->SetNumberField(TEXT("slamBloodSamples"),SlamBloodSamples);Item->SetNumberField(TEXT("maxSlamGroundError"),MaxSlamGroundError);Item->SetBoolField(TEXT("slamGroundAndTorsoCorrect"),SlamGroundCorrect);}
            Item->SetNumberField(TEXT("paintedMaterialContactSamples"),PaintedContactSamples);Item->SetNumberField(TEXT("monotonicTimelineStart"),RecordAudio?CaseWallAt-AnimationRecordingWallRequestedAt:0);Item->SetNumberField(TEXT("monotonicTimelineEnd"),RecordAudio?FPlatformTime::Seconds()-AnimationRecordingWallRequestedAt:0);
            if(Spec.Expected==AnimationId::BossFist) {Item->SetNumberField(TEXT("paintedBossContactSamples"),BossContactSamples);Item->SetNumberField(TEXT("maxPaintedBossGapX"),MaxBossContactGapX);Item->SetNumberField(TEXT("maxPaintedBossGapY"),MaxBossContactGapY);Item->SetNumberField(TEXT("bossBloodSamples"),BossBloodSamples);Item->SetNumberField(TEXT("maxBloodAnchorError"),MaxBloodAnchorError);}
            if(Spec.OpeningDialogue) {const CombatDialogueLine Line=EnemyCombatLine(Spec.Enemy,false,true);Item->SetStringField(TEXT("openingCue"),UTF8_TO_TCHAR(Line.Cue));Item->SetStringField(TEXT("openingText"),UTF8_TO_TCHAR(Line.Text));}
            Item->SetNumberField(TEXT("maxRenderedTriangles"),MaxTriangles);Item->SetNumberField(TEXT("uniqueHandProbes"),RenderedHands.Num());Item->SetNumberField(TEXT("uniqueHeadProbes"),RenderedHeads.Num());Item->SetNumberField(TEXT("maxRenderedTravel"),MaxTravel);Item->SetNumberField(TEXT("maxSampledPoseBlend"),MaxPoseBlend);Item->SetNumberField(TEXT("maxBloodParticles"),MaxBloodParticles);Item->SetNumberField(TEXT("maxBloodStains"),MaxBloodStains);Reviews.Add(MakeShared<FJsonValueObject>(Item));
            ++CaseIndex;Phase=CaseIndex>=CaseCount?8:0;return;
        }
        if(SmokeTime>=NextCapture) {
            // Reduced Drink has two distinct sip keys inside a .135s interval.
            // Capture the unchanged natural clock densely enough to witness both.
            const bool DetailedActionCapture=Spec.Expected==AnimationId::Drink||(Spec.Class==ClassId::Necromancer&&Spec.Action==ActionId::RangedAttack);
            NextCapture=SmokeTime+(DetailedActionCapture?1.f/30.f:1.f/12.f);
            const FString Name=FString::Printf(TEXT("%s/%04d.png"),Spec.Id,FrameIndex++);
            auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("file"),Name);Frame->SetNumberField(TEXT("time"),SmokeTime-CaseAt);Frame->SetNumberField(TEXT("timelineTime"),SmokeTime-RecordingAt);Frame->SetNumberField(TEXT("eventIndex"),AnimationIndex);Frame->SetNumberField(TEXT("eventTime"),AnimationTime);
            Frame->SetStringField(TEXT("captureActor"),TEXT("combat_"));
            Frame->SetNumberField(TEXT("monotonicTime"),FPlatformTime::Seconds()-CaseWallAt);Frame->SetNumberField(TEXT("monotonicTimelineTime"),RecordAudio?FPlatformTime::Seconds()-AnimationRecordingWallRequestedAt:0);Frame->SetNumberField(TEXT("engineFrame"),static_cast<double>(GFrameCounter));Frame->SetNumberField(TEXT("lastHUDDrawFrame"),static_cast<double>(LastHUDDrawFrame));
            Frame->SetNumberField(TEXT("displayHealth"),DisplayHP);Frame->SetNumberField(TEXT("displayResource"),DisplayResource);Frame->SetBoolField(TEXT("inputLocked"),AnimationIndex>=0);
            TArray<TSharedPtr<FJsonValue>> EnemyValues;for(float HP:EnemyDisplayHP)EnemyValues.Add(MakeShared<FJsonValueNumber>(HP));Frame->SetArrayField(TEXT("displayEnemyHealth"),EnemyValues);
            auto CueTimes=MakeShared<FJsonObject>();for(const auto& Cue:LastSoundTime)CueTimes->SetNumberField(Cue.Key.ToString(),Cue.Value-RecordingAt);Frame->SetObjectField(TEXT("lastAcceptedCueTimes"),CueTimes);
            auto CueWall=MakeShared<FJsonObject>();for(const auto& Cue:LastSoundMonotonic)if(Cue.Value>=AnimationRecordingWallRequestedAt)CueWall->SetNumberField(Cue.Key.ToString(),Cue.Value-AnimationRecordingWallRequestedAt);Frame->SetObjectField(TEXT("lastAcceptedCueMonotonicTimes"),CueWall);
            Frame->SetObjectField(TEXT("renderWitness"),SmokeCombatWitnessJSON(CombatRenderWitness,true));
            if(AnimationIndex>=0&&AnimationIndex<static_cast<int>(Combat.LastAnimations.size())) {
                const auto& E=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
                Frame->SetStringField(TEXT("event"),UTF8_TO_TCHAR(AnimationName(E.Type)));Frame->SetNumberField(TEXT("actor"),E.Actor);Frame->SetNumberField(TEXT("target"),E.Target);Frame->SetNumberField(TEXT("progress"),AnimationTime/AnimationDuration(E));
                Frame->SetStringField(TEXT("sampledPhase"),UTF8_TO_TCHAR(CombatPhaseName(SampleReviewStage(E,AnimationTime).Phase)));
            }
            else {Frame->SetStringField(TEXT("event"),TEXT("idle"));Frame->SetNumberField(TEXT("progress"),0);}
            Frames.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(ReviewRoot/Name,Frame);
        }
        return;
    }
    // Inspect the same rectangles rendered by Button and consumed by Click.
    // Require two matching ticks so a screen/submenu transition cannot audit
    // the previous frame's controls. Atlas review grids are deliberately not
    // player-facing UI. Disabled controls remain part of the hit-test audit.
    if(SmokeAtlasReview<0&&!Buttons.IsEmpty()) {
        const TCHAR* ScreenNames[]={TEXT("main"),TEXT("creation"),TEXT("intro"),TEXT("exploration"),TEXT("combat"),TEXT("pause"),TEXT("inventory"),TEXT("journal"),TEXT("settings"),TEXT("ending"),TEXT("defeat")};
        const int ScreenIndex=static_cast<int>(Screen);
        FString Surface=ScreenNames[ScreenIndex];
        if(Screen==EDemoScreen::Creation)Surface+=FString::Printf(TEXT("-class%d"),SelectedClass);
        if(Screen==EDemoScreen::Combat)Surface+=FString::Printf(TEXT("-class%d-menu%d-enemies%d"),SelectedClass,CombatMenu,static_cast<int>(Combat.Enemies.size()));
        FString Layout=Surface;
        for(const FDemoButton& B:Buttons)Layout+=FString::Printf(TEXT("|%s:%.2f,%.2f,%.2f,%.2f"),*B.Id,B.Pos.X,B.Pos.Y,B.Size.X,B.Size.Y);
        if(Layout==PreviousControlLayout&&!VerifiedControlLayouts.Contains(Layout)) {
            VerifiedControlLayouts.Add(Layout);VerifiedControlScreens.Add(ScreenIndex);
            bool BoundsValid=true,NoOverlap=true,UniqueIds=true;
            FString BadBounds,BadOverlap,BadIds;
            TSet<FString> Ids;TArray<TSharedPtr<FJsonValue>> Rectangles;
            for(int I=0;I<Buttons.Num();++I) {
                const FDemoButton& B=Buttons[I];
                const bool Finite=FMath::IsFinite(B.Pos.X)&&FMath::IsFinite(B.Pos.Y)&&FMath::IsFinite(B.Size.X)&&FMath::IsFinite(B.Size.Y);
                if(!Finite||B.Size.X<=0||B.Size.Y<=0||B.Pos.X<0||B.Pos.Y<0||B.Pos.X+B.Size.X>1280.01||B.Pos.Y+B.Size.Y>720.01) {BoundsValid=false;BadBounds+=B.Id+TEXT(" ");}
                if(B.Id.IsEmpty()||Ids.Contains(B.Id)) {UniqueIds=false;BadIds+=B.Id+TEXT(" ");}Ids.Add(B.Id);
                auto Rect=MakeShared<FJsonObject>();Rect->SetStringField(TEXT("id"),B.Id);Rect->SetNumberField(TEXT("x"),B.Pos.X);Rect->SetNumberField(TEXT("y"),B.Pos.Y);Rect->SetNumberField(TEXT("width"),B.Size.X);Rect->SetNumberField(TEXT("height"),B.Size.Y);Rect->SetBoolField(TEXT("enabled"),B.Enabled);Rectangles.Add(MakeShared<FJsonValueObject>(Rect));
                for(int J=0;J<I;++J) {
                    const FDemoButton& Other=Buttons[J];
                    const double W=FMath::Min(B.Pos.X+B.Size.X,Other.Pos.X+Other.Size.X)-FMath::Max(B.Pos.X,Other.Pos.X);
                    const double H=FMath::Min(B.Pos.Y+B.Size.Y,Other.Pos.Y+Other.Size.Y)-FMath::Max(B.Pos.Y,Other.Pos.Y);
                    if(W>.01&&H>.01) {NoOverlap=false;BadOverlap+=Other.Id+TEXT("/")+B.Id+TEXT(" ");}
                }
            }
            SmokeCheck(BoundsValid,TEXT("Rendered controls stay inside the 1280 x 720 UI bounds: ")+Surface+(BoundsValid?FString():TEXT(" invalid ")+BadBounds));
            SmokeCheck(NoOverlap,TEXT("Rendered interactive controls have no pairwise overlap: ")+Surface+(NoOverlap?FString():TEXT(" overlapping ")+BadOverlap));
            SmokeCheck(UniqueIds,TEXT("Rendered controls have unique nonempty action IDs: ")+Surface+(UniqueIds?FString():TEXT(" duplicate ")+BadIds));
            SmokeCheck(TexturedVisualCount>0,TEXT("Rendered UI surface uses loaded texture artwork: ")+Surface);
            SmokeCheck(UntexturedPrimitiveCount==0,TEXT("Rendered UI surface contains no untextured primitives: ")+Surface);
            auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("surface"),Surface);Review->SetNumberField(TEXT("renderWidth"),Viewport?Viewport->GetSizeXY().X:0);Review->SetNumberField(TEXT("renderHeight"),Viewport?Viewport->GetSizeXY().Y:0);Review->SetBoolField(TEXT("boundsValid"),BoundsValid);Review->SetBoolField(TEXT("noPairwiseOverlap"),NoOverlap);Review->SetBoolField(TEXT("uniqueActionIds"),UniqueIds);Review->SetArrayField(TEXT("controls"),Rectangles);ControlLayoutReviews.Add(MakeShared<FJsonValueObject>(Review));
            Review->SetNumberField(TEXT("texturedVisuals"),TexturedVisualCount);Review->SetNumberField(TEXT("untexturedPrimitives"),UntexturedPrimitiveCount);
        }
        PreviousControlLayout=Layout;
    }else PreviousControlLayout.Empty();
    // Keep the virtual offscreen cursor over the control across real draw
    // frames, just as held keyboard and analog fixtures retain their state.
    if(!HeldHover.IsEmpty())NativeClick(HeldHover,false,false);
    if(SmokeStage==0&&SmokeTime>1) {
        if(Viewport)RequestedResolution=Viewport->GetSizeXY();
        SmokeCheck(Textures.Num()==SmokeExpectedTextureCount(),TEXT("All fixed runtime textures and unique registered complete-frame banks are loaded"));
        UTexture2D* Sconce=Textures.FindRef(TEXT("wall_sconce"));
        SmokeCheck(Sconce&&Sconce->GetSizeX()==1208&&Sconce->GetSizeY()==1302,
            TEXT("The actual wall-mounted sconce retains its approved transparent source dimensions"));
        unsigned AuthoredCount=0;const AuthoredBank* Banks=AuthoredBanks(AuthoredCount);
        for(unsigned I=0;I<AuthoredCount;++I) {
            const auto& Bank=Banks[I];UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.TextureName)));
            SmokeCheck(ValidAuthoredBank(Bank)&&Texture&&Texture->GetSizeX()==Bank.TextureWidth&&Texture->GetSizeY()==Bank.TextureHeight
                &&Texture->GetResource()&&Texture->GetResource()->TextureRHI.IsValid(),TEXT("Measured complete-frame bank has its exact initialized native texture: ")+FString(UTF8_TO_TCHAR(Bank.TextureName)));
        }
        for(const auto& Entry:Textures) {
            UTexture2D* Texture=Entry.Value;
            SmokeCheck(Texture!=nullptr,TEXT("Texture loaded: ")+Entry.Key.ToString());
            const FTextureResource* Resource=Texture?Texture->GetResource():nullptr;
            const bool GPUReady=Resource&&Resource->IsInitialized()&&Resource->TextureRHI.IsValid();
            const bool Resident=Texture&&!Texture->HasPendingInitOrStreaming()&&Texture->IsFullyStreamedIn();
            SmokeCheck(GPUReady&&Resident,TEXT("Texture has initialized resident GPU data: ")+Entry.Key.ToString());
            UE_LOG(LogTemp,Display,TEXT("MALEDICTION TEXTURE: %s CPUformat=%s GPUformat=%s ready=%d resident=%d size=%dx%d"),
                *Entry.Key.ToString(),Texture?GPixelFormats[Texture->GetPixelFormat()].Name:TEXT("missing"),
                GPUReady?GPixelFormats[Resource->TextureRHI->GetFormat()].Name:TEXT("missing"),GPUReady,Resident,
                Texture?Texture->GetSizeX():0,Texture?Texture->GetSizeY():0);
        }
        for(int AreaIndex=0;AreaIndex<static_cast<int>(WorldRooms().size());++AreaIndex) {
            const char* MapName=MapArtTextureName(AreaIndex);const FString Name=MapName?UTF8_TO_TCHAR(MapName):TEXT("missing");
            const UTexture2D* Texture=MapName?Textures.FindRef(FName(*Name)):nullptr;
            SmokeCheck(Texture&&Texture->GetSizeX()==3840&&Texture->GetSizeY()==2160,
                TEXT("Unique area ground painting is actual UHD 3840 x 2160: ")+Name);
            const Room& Room=WorldRooms()[static_cast<size_t>(AreaIndex)];
            bool Valid=Texture&&Room.Width==54&&Room.Height==36;TSet<FIntPoint> PaintedRegions;
            for(int Y=0;Y<Room.Height;++Y)for(int X=0;X<Room.Width;++X) {
                const MapArtUV UV=MapArtTileUV(X,Y);
                Valid&=UV.IsValid()&&UV.U>=0&&UV.V>=0&&UV.U+UV.Width<=1.00001f&&UV.V+UV.Height<=1.00001f;
                if(Texture) {
                    Valid&=FMath::IsNearlyEqual(UV.Width*Texture->GetSizeX(),60.f,.01f)&&FMath::IsNearlyEqual(UV.Height*Texture->GetSizeY(),60.f,.01f);
                    PaintedRegions.Add(FIntPoint(FMath::RoundToInt(UV.U*Texture->GetSizeX()),FMath::RoundToInt(UV.V*Texture->GetSizeY())));
                }
            }
            SmokeCheck(Valid&&PaintedRegions.Num()==Room.Width*Room.Height,
                TEXT("Every live room cell selects a unique in-bounds 60-pixel painted region: ")+Name);
        }
        for(const TCHAR* Name:{TEXT("combat_cellblock"),TEXT("combat_cold_passage"),TEXT("combat_vigil_room"),TEXT("combat_armory"),TEXT("combat_riot_gallery"),TEXT("combat_medical_chamber")}) {
            const UTexture2D* Texture=Textures.FindRef(FName(Name));
            SmokeCheck(Texture&&Texture->GetSizeX()==3840&&Texture->GetSizeY()==2160,FString(TEXT("Combat stage is actual UHD 3840 x 2160: "))+Name);
        }
        TArray<const char*> AlphaAtlasNames={"vampire_atlas","werewolf_atlas","necromancer_atlas","enemies_atlas","additional_enemies_atlas","prison_props_atlas","vampire_unarmed_atlas","werewolf_unarmed_atlas","necromancer_unarmed_atlas"};
        for(const char* Name:WorldActorSheetNames)AlphaAtlasNames.Add(Name);
        for(const char* Name:AlphaAtlasNames) {
            const UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Name)));bool Valid=Texture!=nullptr;
            SmokeCheck(Texture&&(Texture->GetPixelFormat()==PF_B8G8R8A8||Texture->GetPixelFormat()==PF_R8G8B8A8),
                FString(TEXT("Sprite texture preserves uncompressed alpha: "))+UTF8_TO_TCHAR(Name));
            if(Texture)for(int Cell=0;Cell<16;++Cell) {
                const AtlasFrameLayout* Frame=FindAtlasFrame(Name,Cell);
                Valid&=Frame&&Frame->PatchCount>0&&Frame->ReferenceHeight>0;
                if(!Frame)continue;
                Valid&=Frame->Source.Left>=0&&Frame->Source.Top>=0&&Frame->Source.Right<=Texture->GetSizeX()&&Frame->Source.Bottom<=Texture->GetSizeY();
                Valid&=Frame->AnchorX>=Frame->Source.Left&&Frame->AnchorX<=Frame->Source.Right&&Frame->AnchorY>=Frame->Source.Top&&Frame->AnchorY<=Frame->Source.Bottom;
                for(unsigned P=0;P<Frame->PatchCount;++P) {
                    const AtlasPixelRect& Patch=GetAtlasPatch(*Frame,P);const AtlasUV UV=NormalizedAtlasUV(Patch,Texture->GetSizeX(),Texture->GetSizeY());
                    Valid&=Patch.Width()>0&&Patch.Height()>0&&Patch.Left>=Frame->Source.Left&&Patch.Top>=Frame->Source.Top&&Patch.Right<=Frame->Source.Right&&Patch.Bottom<=Frame->Source.Bottom;
                    Valid&=UV.U>=0&&UV.V>=0&&UV.Width>0&&UV.Height>0&&UV.U+UV.Width<=1.00001f&&UV.V+UV.Height<=1.00001f;
                }
            }
            SmokeCheck(Valid,FString(TEXT("Alpha-safe render patch bounds UVs and anchors valid: "))+UTF8_TO_TCHAR(Name));
        }
        const UTexture2D* CandleBloom=Textures.FindRef(TEXT("candle_bloom"));
        SmokeCheck(CandleBloom&&CandleBloom->GetSizeX()==1254&&CandleBloom->GetSizeY()==1254
            &&(CandleBloom->GetPixelFormat()==PF_B8G8R8A8||CandleBloom->GetPixelFormat()==PF_R8G8B8A8),
            TEXT("Painted additive candle bloom retains native 1254-square dimensions and uncompressed alpha"));
        for(const char* Name:{"ui_chrome_atlas","ui_items_vfx_atlas","social_marker_atlas"}) {
            const UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Name)));
            const bool Alpha=Texture&&(Texture->GetPixelFormat()==PF_B8G8R8A8||Texture->GetPixelFormat()==PF_R8G8B8A8);
            SmokeCheck(Alpha&&Texture->GetSizeX()==VisualTextureAtlasWidth&&Texture->GetSizeY()==VisualTextureAtlasHeight,
                FString(TEXT("Real UI VFX texture retains original dimensions and uncompressed alpha: "))+UTF8_TO_TCHAR(Name));
            bool Valid=Texture!=nullptr;
            for(int Cell=0;Cell<16;++Cell) {
                const TextureRect* Rect=FindVisualTextureRect(Name,Cell);
                Valid&=Rect&&Rect->Width()>0&&Rect->Height()>0&&Rect->Left>=0&&Rect->Top>=0
                    &&Rect->Right<=VisualTextureAtlasWidth&&Rect->Bottom<=VisualTextureAtlasHeight;
                if(!Rect)continue;
                for(int Other=0;Other<Cell;++Other) {
                    const TextureRect* Prior=FindVisualTextureRect(Name,Other);
                    if(Prior)Valid&=FMath::Min(Rect->Right,Prior->Right)<=FMath::Max(Rect->Left,Prior->Left)
                        ||FMath::Min(Rect->Bottom,Prior->Bottom)<=FMath::Max(Rect->Top,Prior->Top);
                }
            }
            Valid&=FindVisualTextureRect(Name,-1)==nullptr&&FindVisualTextureRect(Name,16)==nullptr;
            SmokeCheck(Valid,FString(TEXT("All sixteen measured UI VFX texture crops are isolated and in bounds: "))+UTF8_TO_TCHAR(Name));
        }
        for(const char* AtlasName:{"combat_effects_atlas","world_dressing_atlas","vigil_furniture_atlas","world_floor_details_atlas"}) {
            const UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(AtlasName)));
            const bool Alpha=Texture&&(Texture->GetPixelFormat()==PF_B8G8R8A8||Texture->GetPixelFormat()==PF_R8G8B8A8);
            SmokeCheck(Alpha&&Texture->GetSizeX()==VisualTextureAtlasWidth&&Texture->GetSizeY()==VisualTextureAtlasHeight,
                FString(TEXT("Painted effect or station sheet retains native dimensions and uncompressed alpha: "))+UTF8_TO_TCHAR(AtlasName));
            bool Valid=Texture!=nullptr;
            for(int Cell=0;Cell<4;++Cell) {
                const TextureRect* Rect=FindVisualTextureRect(AtlasName,Cell);
                Valid&=Rect&&Rect->Width()>0&&Rect->Height()>0&&Rect->Left>=0&&Rect->Top>=0
                    &&Rect->Right<=VisualTextureAtlasWidth&&Rect->Bottom<=VisualTextureAtlasHeight;
                if(!Rect)continue;
                for(int Other=0;Other<Cell;++Other) {
                    const TextureRect* Prior=FindVisualTextureRect(AtlasName,Other);
                    if(Prior)Valid&=FMath::Min(Rect->Right,Prior->Right)<=FMath::Max(Rect->Left,Prior->Left)
                        ||FMath::Min(Rect->Bottom,Prior->Bottom)<=FMath::Max(Rect->Top,Prior->Top);
                }
            }
            Valid&=FindVisualTextureRect(AtlasName,-1)==nullptr&&FindVisualTextureRect(AtlasName,4)==nullptr;
            SmokeCheck(Valid,FString(TEXT("Four measured effect or station texture crops are isolated and in bounds: "))+UTF8_TO_TCHAR(AtlasName));
        }
        for(int C=0;C<3;++C) {
            const char* Name=AppearanceHeadAtlas(static_cast<ClassId>(C));
            const UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(Name)));
            SmokeCheck(Texture&&Texture->GetSizeX()==AppearanceAtlasWidth&&Texture->GetSizeY()==AppearanceAtlasHeight
                &&(Texture->GetPixelFormat()==PF_B8G8R8A8||Texture->GetPixelFormat()==PF_R8G8B8A8),
                FString(TEXT("Approved male head atlas retains source dimensions and alpha: "))+UTF8_TO_TCHAR(Name));
            for(int HeadIndex=0;HeadIndex<AppearanceHeadCount;++HeadIndex)for(int View=0;View<4;++View) {
                const AppearanceHeadFrame* Frame=FindAppearanceHeadFrame(Name,HeadIndex,View);
                SmokeCheck(Frame&&Frame->Ink.Width()>0&&Frame->Ink.Height()>0&&Frame->Ink.Left>=0&&Frame->Ink.Top>=0
                    &&Frame->Ink.Right<=AppearanceAtlasWidth&&Frame->Ink.Bottom<=AppearanceAtlasHeight&&Frame->ReferenceHeight>0
                    &&Frame->NeckX>=Frame->Ink.Left&&Frame->NeckX<=Frame->Ink.Right&&Frame->NeckY>=Frame->Ink.Top&&Frame->NeckY<=Frame->Ink.Bottom,
                    FString::Printf(TEXT("Approved head crop and neck anchor are in bounds: %s option %d view %d"),UTF8_TO_TCHAR(Name),HeadIndex,View));
            }
            SmokeCheck(!FindAppearanceHeadFrame(Name,-1,0)&&!FindAppearanceHeadFrame(Name,AppearanceHeadCount,0)
                &&!FindAppearanceHeadFrame(Name,0,-1)&&!FindAppearanceHeadFrame(Name,0,4),
                FString(TEXT("Approved head atlas rejects out-of-range options and views: "))+UTF8_TO_TCHAR(Name));
        }
        SmokeCheck(TitleFont!=nullptr,TEXT("Gothic title font loaded"));
        SmokeCheck(BodyFont!=nullptr,TEXT("Almendra body font loaded"));
        SmokeCheck(HeadingFont!=nullptr,TEXT("Almendra heading font loaded"));
        UMaterial* BaseAppearance=AppearanceMaterial?AppearanceMaterial->GetMaterial():nullptr;
        const FMaterialResource* AppearanceResource=BaseAppearance?BaseAppearance->GetMaterialResource(GMaxRHIShaderPlatform):nullptr;
        SmokeCheck(AppearanceResource&&AppearanceResource->GetGameThreadShaderMap(),TEXT("Approved appearance UI material has a compiled resident shader map"));
        for(UFont* Font:{TitleFont.Get(),BodyFont.Get(),HeadingFont.Get()}) {
            const FCompositeFont* Composite=Font?Font->GetCompositeFont():nullptr;
            bool InlineData=Composite&&!Composite->DefaultTypeface.Fonts.IsEmpty();
            if(Composite)for(const FTypefaceEntry& Face:Composite->DefaultTypeface.Fonts) {
                const FFontFaceDataConstPtr Data=Face.Font.GetFontFaceData();
                InlineData&=Face.Font.HasFont()&&Data.IsValid()&&Data->HasData();
            }
            SmokeCheck(InlineData,TEXT("Font has available embedded glyph data: ")+(Font?Font->GetName():TEXT("missing")));
        }
        if(RecordAudio) {
            // Automation may leave Codex foreground. The platform normally
            // mutes an unfocused game; keep only this recording fixture audible
            // and restore the normal focus policy before orderly exit.
            MusicVolume=.70f;SFXVolume=.72f;VoiceVolume=1.f;UpdateMix();
            PreviousUnfocusedVolume=FApp::GetUnfocusedVolumeMultiplier();PreviousAppVolume=FApp::GetVolumeMultiplier();
            FApp::SetUnfocusedVolumeMultiplier(1.f);FApp::SetVolumeMultiplier(1.f);
            IFileManager::Get().MakeDirectory(*AudioReviewDir,true);
            IFileManager::Get().Delete(*AudioReviewFile,false,false,true);
            RecordingStartedAt=Time;RecordingWallRequestedAt=FPlatformTime::Seconds();
            UAudioMixerBlueprintLibrary::StartRecordingOutput(this,240.f);RecordingWallReturnedAt=FPlatformTime::Seconds();
            UE_LOG(LogTemp,Display,TEXT("MALEDICTION AUDIO REVIEW: recording game master mix to %s"),*AudioReviewFile);
        }
        const bool Offscreen=FSlateApplication::Get().IsRenderingOffScreen();
        SmokeCheck((DisplayModesKnown&&!FullscreenModes.IsEmpty())
            ||(Offscreen&&!DisplayModesKnown&&FullscreenModes.IsEmpty()&&!SupportsFullscreen(1920,1080)&&!SupportsFullscreen(3840,2160)),
            TEXT("Onscreen fullscreen availability uses physical display modes; a monitorless offscreen viewport safely disables fullscreen"));
        SmokeCheck(Sounds.Num()==63,TEXT("63 offline music, voice and recorded Foley SFX assets registered"));
        for(const auto& Entry:Sounds)SmokeCheck(Entry.Value!=nullptr,TEXT("Audio loaded: ")+Entry.Key.ToString());
        SmokeCheck(Music&&Music->IsPlaying(),TEXT("Exploration music is playing through the audio component"));
        SmokeCheck(Ambience&&Ambience->IsPlaying(),TEXT("Prison ambience loop is playing through the audio component"));
        SmokeCheck(SavePath().StartsWith(TEXT("K:")),TEXT("Save location stays on K drive"));
        SmokeCheck(ViewportClient&&ViewportClient->GetMouseCaptureMode()==EMouseCaptureMode::CaptureDuringMouseDown,
            TEXT("Menu input forwards the first click instead of permanent game capture"));
        SmokeCheck(ViewportClient&&ViewportClient->GetMouseLockMode()==EMouseLockMode::DoNotLock&&GetOwningPlayerController()->bShowMouseCursor,
            TEXT("Menus retain visible cursor and unlocked absolute mouse input"));
        // SavePath redirects this exact filename while Smoke is true.
        IFileManager::Get().Delete(*SavePath(),false,false,true);
        Shot(TEXT("01-main.png"));SmokeStage=100;
    }
    else if(SmokeStage>=100&&SmokeStage<200&&SmokeTime>3+(SmokeStage-100)*.22f) {
        // Each case runs after another real render frame has populated Buttons.
        // Fixtures set state only; every control under test uses the same Slate
        // viewport entry points as native mouse/keyboard events.
        switch(SmokeStage-100) {
            case 0: NativeClick(TEXT("continue"));SmokeCheck(Screen==EDemoScreen::Main&&!Toast.IsEmpty(),TEXT("Disabled Continue explains that no saved character exists"));break;
            case 1: NativeSelect(TEXT("settings"));SmokeCheck(Screen==EDemoScreen::Settings,TEXT("Viewport arrow navigation and Enter open Settings"));Shot(TEXT("08-settings.png"));break;
            case 2: {float V=MusicVolume;NativeClick(TEXT("mix_music+"));SmokeCheck(FMath::IsNearlyEqual(MusicVolume,FMath::Min(1.f,V+.1f)),TEXT("Music plus control"));break;}
            case 3: {float V=MusicVolume;NativeClick(TEXT("mix_music-"));SmokeCheck(FMath::IsNearlyEqual(MusicVolume,FMath::Max(0.f,V-.1f)),TEXT("Music minus control"));break;}
            case 4: {float V=SFXVolume;NativeClick(TEXT("mix_fx+"));SmokeCheck(FMath::IsNearlyEqual(SFXVolume,FMath::Min(1.f,V+.1f)),TEXT("Effects plus control"));break;}
            case 5: {float V=SFXVolume;NativeClick(TEXT("mix_fx-"));SmokeCheck(FMath::IsNearlyEqual(SFXVolume,FMath::Max(0.f,V-.1f)),TEXT("Effects minus control"));break;}
            case 6: {float V=VoiceVolume;NativeClick(TEXT("mix_voice+"));SmokeCheck(FMath::IsNearlyEqual(VoiceVolume,FMath::Min(1.f,V+.1f)),TEXT("Voice plus control"));break;}
            case 7: {float V=VoiceVolume;NativeClick(TEXT("mix_voice-"));SmokeCheck(FMath::IsNearlyEqual(VoiceVolume,FMath::Max(0.f,V-.1f)),TEXT("Voice minus control"));break;}
            case 8: {bool V=ReducedMotion;NativeClick(TEXT("motion"));SmokeCheck(ReducedMotion!=V,TEXT("Reduced motion toggle"));break;}
            case 9: NativeClick(TEXT("motion"));break;
            case 10: {bool V=Subtitles;NativeClick(TEXT("subtitles"));SmokeCheck(Subtitles!=V,TEXT("Subtitles toggle"));break;}
            case 11: NativeClick(TEXT("subtitles"));break;
            case 12: {float V=Brightness;NativeClick(TEXT("brightness"));SmokeCheck(Brightness!=V,TEXT("Brightness control"));break;}
            case 13: NativeClick(TEXT("back"));SmokeCheck(Screen==EDemoScreen::Main,TEXT("Settings Save and return mouse control"));SmokeCheck(IFileManager::Get().FileExists(*SavePath(TEXT("malediction-settings.json"))),TEXT("Settings Save writes isolated preferences file"));break;
            case 14: NativeClick(TEXT("settings"));SmokeCheck(Screen==EDemoScreen::Settings,TEXT("First native mouse click opens Settings"));break;
            case 15: NativeKey(EKeys::Escape);SmokeCheck(Screen==EDemoScreen::Main,TEXT("Settings Escape returns to its calling screen"));break;
            case 16: NativeKey(EKeys::Enter);SmokeCheck(Screen==EDemoScreen::Creation,TEXT("Native Enter opens New Game"));break;
            case 17: NativeClick(TEXT("class0"));SmokeCheck(SelectedClass==0,TEXT("Vampire class button"));Shot(TEXT("12-creation-vampire.png"));break;
            case 18: NativeClick(TEXT("class1"));SmokeCheck(SelectedClass==1,TEXT("Werewolf class button"));Shot(TEXT("13-creation-werewolf.png"));break;
            case 19: NativeClick(TEXT("class2"));SmokeCheck(SelectedClass==2,TEXT("Necromancer class button"));Shot(TEXT("14-creation-necromancer.png"));break;
            case 20: NativeClick(TEXT("name"));SmokeCheck(Naming&&CharacterName.IsEmpty(),TEXT("Name control enters text editing"));break;
            case 21:
                NativeKey(EKeys::A);NativeKey(EKeys::D);NativeKey(EKeys::A);NativeKey(EKeys::BackSpace);NativeKey(EKeys::M);NativeKey(EKeys::Enter);
                SmokeCheck(!Naming&&CharacterName==TEXT("ADM"),TEXT("Native letters Backspace and Enter edit character name"));
                NativeKey(EKeys::Gamepad_FaceButton_Bottom);
                SmokeCheck(Naming,TEXT("Controller A enters the focused Name field"));
                NativeKey(EKeys::Gamepad_FaceButton_Right);
                SmokeCheck(!Naming&&CharacterName==TEXT("ADM"),TEXT("Controller B cancels Name and restores the prior name"));
                NativeKey(EKeys::Gamepad_FaceButton_Bottom);NativeKey(EKeys::Gamepad_FaceButton_Bottom);
                SmokeCheck(!Naming&&CharacterName==TEXT("ADM"),TEXT("Controller A confirms an empty Name safely without trapping or erasing the character"));
                NativeKey(EKeys::Gamepad_FaceButton_Bottom);NativeKey(EKeys::Q);NativeKey(EKeys::Gamepad_Special_Right);
                SmokeCheck(!Naming&&CharacterName==TEXT("ADM"),TEXT("Controller Start cancels a partially edited Name and restores the prior name"));
                break;
            case 22: NativeClick(TEXT("head_0"));SmokeCheck(Head==0,TEXT("Approved head direct selection"));break;
            case 23: NativeClick(TEXT("tone_0"));SmokeCheck(Complexion==0,TEXT("Approved skin or fur tone direct selection"));break;
            case 24: NativeClick(TEXT("accent_0"));SmokeCheck(Accent==0,TEXT("Approved cloth swatch direct selection"));break;
            case 25: SmokeCheck(Build==1&&Eye==3,TEXT("Necromancer body and green eyes remain fixed class design properties"));break;
            case 26: SmokeStage=1800;SmokeTime=2.9f;return;
            case 27: NativeKey(EKeys::Escape);SmokeCheck(Screen==EDemoScreen::Main,TEXT("Creation Escape returns to Main"));break;
            case 28: NativeClick(TEXT("new"));SmokeCheck(Screen==EDemoScreen::Creation,TEXT("Native mouse viewport path opens New Game"));break;
            case 29: NativeClick(TEXT("start"));SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Class==ClassId::Necromancer,TEXT("Native mouse Start creates chosen character and enters game"));break;
            case 30: NativeKey(EKeys::Escape);SmokeCheck(Screen==EDemoScreen::Pause,TEXT("Native Escape pauses exploration"));Shot(TEXT("11-pause.png"));break;
            case 31: SavedAppearance={Build,Complexion,Accent,Head,Eye};NativeClick(TEXT("save"));SmokeCheck(IFileManager::Get().FileExists(*SavePath()),TEXT("Pause Save writes isolated smoke character"));break;
            case 32: Combat.Player.Health=1;Build=0;Complexion=0;Accent=0;Head=0;Eye=0;NativeClick(TEXT("load"));SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Player.Health==Combat.Player.MaxHealth,TEXT("Pause Load restores saved health and resumes exploration"));SmokeCheck(SavedAppearance==TArray<int>{Build,Complexion,Accent,Head,Eye}&&Build==1&&Eye==3,TEXT("Saved approved head tone cloth and fixed class eyes are restored"));break;
            case 33: NativeKey(EKeys::Escape);break;
            case 34: NativeClick(TEXT("settings"));SmokeCheck(Screen==EDemoScreen::Settings&&ReturnScreen==EDemoScreen::Pause,TEXT("Pause Settings remembers return screen"));break;
            case 35: NativeClick(TEXT("back"));SmokeCheck(Screen==EDemoScreen::Pause,TEXT("Settings returns to Pause"));break;
            case 36: NativeClick(TEXT("inventory"));SmokeCheck(Screen==EDemoScreen::Inventory,TEXT("Pause Inventory control"));Shot(TEXT("09-inventory.png"));break;
            case 37: Toast.Empty();NativeClick(TEXT("equip"));SmokeCheck(!Flags.Contains(TEXT("ranged"))&&!Toast.IsEmpty(),TEXT("Unavailable secondary equipment explains its requirement"));Flags.Add(TEXT("armory_chest"));Flags.Add(TEXT("weapon"));Combat.Player.Health=Combat.Player.MaxHealth-30;Combat.Player.Resource=10;break;
            case 38: NativeClick(TEXT("equip"));SmokeCheck(Flags.Contains(TEXT("ranged")),TEXT("Inventory equips acquired secondary weapon"));break;
            case 39: NativeClick(TEXT("equip"));SmokeCheck(!Flags.Contains(TEXT("ranged")),TEXT("Inventory restores primary weapon"));break;
            case 40: {
                int N=Combat.HealingDraughts;NativeClick(TEXT("heal"));SmokeCheck(Combat.HealingDraughts==N-1&&Combat.Player.Health==Combat.Player.MaxHealth&&Toast.Contains(TEXT("30 Health")),TEXT("Exploration healing consumes one draught and reports the clamped 30 Health gain"));
                NativeKey(EKeys::Up);NativeKey(EKeys::Down);
                SmokeCheck(!MouseNavigation&&Buttons.IsValidIndex(Focus)&&Buttons[Focus].Id==TEXT("heal"),TEXT("Actual inventory keyboard navigation selects the healing details"));
                Shot(TEXT("43-inventory-keyboard-heal.png"));break;
            }
            case 41: {
                int N=Combat.ResourceTonics;NativeClick(TEXT("tonic"));SmokeCheck(Combat.ResourceTonics==N-1&&Combat.Player.Resource==55&&Toast.Contains(TEXT("45 Magic")),TEXT("Exploration tonic restores and reports 45 class resource"));
                NativeClick(TEXT("tonic"),false);Shot(TEXT("09-inventory.png"));break;
            }
            case 42: NativeClick(TEXT("resume"));SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Inventory return control"));break;
            case 43: NativeKey(EKeys::J);SmokeCheck(Screen==EDemoScreen::Journal,TEXT("Native journal shortcut"));Shot(TEXT("10-journal.png"));break;
            case 44: NativeClick(TEXT("resume"));SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Journal return control"));break;
            case 45: NativeKey(EKeys::I);SmokeCheck(Screen==EDemoScreen::Inventory,TEXT("Native inventory shortcut"));break;
            case 46: NativeKey(EKeys::Escape);SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Inventory Escape return"));break;
            case 47: NativeKey(EKeys::Escape);break;
            case 48: NativeClick(TEXT("resume"));SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Pause Resume control"));break;
            case 49: NativeKey(EKeys::F5);SmokeCheck(IFileManager::Get().FileExists(*SavePath()),TEXT("Native F5 save shortcut"));break;
            case 50: Combat.Player.Health=1;NativeKey(EKeys::F9);SmokeCheck(Combat.Player.Health==Combat.Player.MaxHealth,TEXT("Native F9 load shortcut restores health"));break;
            case 51: NativeKey(EKeys::Escape);break;
            case 52: NativeClick(TEXT("main"));SmokeCheck(Screen==EDemoScreen::Main,TEXT("Pause Main menu control"));break;
            case 53: NativeClick(TEXT("continue"));SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Native Continue restores existing character"));break;
            case 54: Position=CellGateInside();NativeKey(EKeys::E);SmokeCheck(Screen==EDemoScreen::Intro,TEXT("Native E interaction reaches guard scene"));break;
            case 55: {SmokeCheck(Voice&&Voice->IsPlaying(),TEXT("Guard scene narration plays through the voice audio component"));float V=ScreenTime;NativeKey(EKeys::Enter);SmokeCheck(ScreenTime>=V+4.9f,TEXT("Native Enter advances guard scene"));break;}
            case 56: AdvanceIntro();BattleFixture();break;
            case 57: NativeClick(TEXT("target_1"));SmokeCheck(Target==1,TEXT("Combat enemy target mouse control"));break;
            case 58: NativeKey(EKeys::Tab);SmokeCheck(Target==0,TEXT("Combat Tab cycles living targets"));break;
            case 59: NativeClick(TEXT("skills"));SmokeCheck(CombatMenu==1,TEXT("Combat Skills control"));break;
            case 60: NativeClick(TEXT("combatback"));SmokeCheck(CombatMenu==0,TEXT("Combat submenu Back control"));break;
            case 61: {int N=Combat.Round;NativeClick(TEXT("defend"));SmokeCheck(Combat.Round==N+1&&AnimationIndex>=0,TEXT("Native Defend spends exactly one turn and animates"));break;}
            case 62: {int N=Combat.Round;NativeClick(TEXT("attack"));SmokeCheck(Combat.Round==N,TEXT("Native combat clicks cannot act during animation"));AnimationIndex=-1;Combat.Player.Health=Combat.Player.MaxHealth/2;NativeKey(EKeys::Four);SmokeCheck(CombatMenu==2,TEXT("Native number shortcut opens combat items"));break;}
            case 63: {int N=Combat.HealingDraughts;NativeClick(TEXT("action_13"));SmokeCheck(Combat.HealingDraughts==N-1&&AnimationIndex>=0,TEXT("Native combat healing item consumes one turn and item"));AnimationIndex=-1;Combat.Player.Resource=10;break;}
            case 64: NativeClick(TEXT("items"));break;
            case 65: {int N=Combat.ResourceTonics;NativeClick(TEXT("action_14"));SmokeCheck(Combat.ResourceTonics==N-1&&Combat.Player.Resource>=55,TEXT("Native combat resource tonic consumes one item"));AnimationIndex=-1;BattleFixture(true);break;}
            case 66: NativeClick(TEXT("flee"));SmokeCheck(Combat.Fled(),TEXT("Native Flee escapes an optional encounter"));AnimationIndex=-1;FinishBattle();SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Flee outcome returns to exploration"));BattleFixture(false);break;
            case 67: {int N=Combat.Round;Toast.Empty();NativeClick(TEXT("flee"));SmokeCheck(!Combat.Fled()&&Combat.Round==N&&!Toast.IsEmpty(),TEXT("Explicit restricted-rule fixture explains disabled Flee without spending a turn"));Combat.Player.Health=1;break;}
            case 68: NativeClick(TEXT("attack"));NativeKey(EKeys::One);SmokeCheck(Combat.Status()==BattleStatus::Defeat,TEXT("Native Attack resolves defeat from low-health fixture"));AnimationIndex=-1;FinishBattle();SmokeCheck(Screen==EDemoScreen::Defeat,TEXT("Defeat screen is reachable"));Shot(TEXT("15-defeat.png"));break;
            case 69: NativeClick(TEXT("retry"));SmokeCheck(Screen==EDemoScreen::Combat&&Combat.Player.Health>0&&Combat.Status()==BattleStatus::Fighting,TEXT("Defeat Retry restarts real encounter"));AnimationIndex=-1;Combat.Player.Health=0;SetScreen(EDemoScreen::Defeat);break;
            case 70: NativeClick(TEXT("load"));SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Player.Health>0,TEXT("Defeat Load restores playable save"));SetScreen(EDemoScreen::Defeat);break;
            case 71: NativeClick(TEXT("main"));SmokeCheck(Screen==EDemoScreen::Main,TEXT("Defeat Main menu control"));break;
            case 72: NativeKey(EKeys::Enter);break;
            case 73: NativeClick(TEXT("back"));SmokeCheck(Screen==EDemoScreen::Main,TEXT("Creation Back mouse control"));break;
            case 74: NativeClick(TEXT("settings"));break;
            case 75: NativeClick(TEXT("window"));break;
            case 76: SmokeCheck(ResolutionAccepted(1280,720,EWindowMode::Windowed),TEXT("Window settings control requests 1280 x 720 window mode"));NativeClick(TEXT("fullscreen"));break;
            case 77:
                SmokeCheck(SupportsFullscreen(1920,1080)?ResolutionAccepted(1920,1080,EWindowMode::Fullscreen)
                    :(!Toast.IsEmpty()&&ResolutionAccepted(1280,720,EWindowMode::Windowed)),TEXT("1080p control applies a supported fullscreen mode or explains unavailable display support"));
                Before4KResolution=FIntPoint(GSystemResolution.ResX,GSystemResolution.ResY);Before4KMode=GSystemResolution.WindowMode;Toast.Empty();NativeClick(TEXT("4k"));break;
            case 78:
                SmokeCheck(SupportsFullscreen(3840,2160)?ResolutionAccepted(3840,2160,EWindowMode::Fullscreen)
                    :(!Toast.IsEmpty()&&ResolutionAccepted(Before4KResolution.X,Before4KResolution.Y,Before4KMode)),TEXT("4K control applies a supported fullscreen mode or explains unsupported display without changing resolution"));
                GetOwningPlayerController()->ConsoleCommand(FString::Printf(TEXT("r.SetRes %dx%dw"),RequestedResolution.X,RequestedResolution.Y));break;
            case 79: SmokeCheck(Viewport&&Viewport->GetSizeXY()==RequestedResolution,TEXT("Native input remains valid after resolution changes"));NativeClick(TEXT("back"));break;
            case 80: NativeKey(EKeys::Gamepad_DPad_Down);NativeKey(EKeys::Gamepad_DPad_Up);NativeKey(EKeys::Gamepad_FaceButton_Bottom);SmokeCheck(Screen==EDemoScreen::Creation,TEXT("Native gamepad navigation and confirm mapping"));break;
            case 81: NativeKey(EKeys::Gamepad_FaceButton_Right);SmokeCheck(Screen==EDemoScreen::Main,TEXT("Native gamepad Back mapping"));break;
            case 82: NativeClick(TEXT("settings"));break;
            case 83: {int N=Focus;NativeKey(EKeys::Down,true,true);SmokeCheck(Focus==(N+1)%Buttons.Num(),TEXT("Held keyboard navigation repeats through viewport input"));break;}
            case 84: NativeKey(EKeys::Escape);SmokeStage=300;SmokeTime=2.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=1800&&SmokeStage<1860&&SmokeTime>3+(SmokeStage-1800)*.20f) {
        const int C=(SmokeStage-1800)/20,Step=(SmokeStage-1800)%20,FixedEye=C==0?0:C==1?2:3;
        if(Step>=3&&Step<=6)AppearanceReviews.Add(MakeShared<FJsonValueObject>(SmokeCheckAppearanceDraw(TEXT("head"),Step-3)));
        else if(Step>=7&&Step<=9)AppearanceReviews.Add(MakeShared<FJsonValueObject>(SmokeCheckAppearanceDraw(TEXT("tone"),Step-7)));
        else if(Step>=10&&Step<=15)AppearanceReviews.Add(MakeShared<FJsonValueObject>(SmokeCheckAppearanceDraw(TEXT("cloth"),Step-10)));
        if(Step==0)NativeClick(FString::Printf(TEXT("class%d"),C));
        else if(Step==1) {
            TSet<FString> Allowed={TEXT("class0"),TEXT("class1"),TEXT("class2"),TEXT("name"),TEXT("back"),TEXT("start")};
            for(int I=0;I<AppearanceHeadCount;++I)Allowed.Add(FString::Printf(TEXT("head_%d"),I));
            for(int I=0;I<AppearanceToneCount;++I)Allowed.Add(FString::Printf(TEXT("tone_%d"),I));
            for(int I=0;I<AppearanceClothCount;++I)Allowed.Add(FString::Printf(TEXT("accent_%d"),I));
            TSet<FString> Actual;for(const auto& B:Buttons)Actual.Add(B.Id);
            bool Exact=Buttons.Num()==19&&Actual.Num()==Allowed.Num();for(const FString& Id:Allowed)Exact&=Actual.Contains(Id);
            SmokeCheck(Exact,FString::Printf(TEXT("Class %d creator exposes exactly the approved nineteen controls and no body eye or adornment extras"),C));
            SmokeCheck(SelectedClass==C&&Build==1&&Eye==FixedEye,FString::Printf(TEXT("Class %d uses its fixed male body and class eye colour"),C));
        }else if(Step>=2&&Step<=5) {
            const int Choice=Step-2;NativeClick(FString::Printf(TEXT("head_%d"),Choice));
            SmokeCheck(Head==Choice,FString::Printf(TEXT("Class %d native head option %d selects the approved variant"),C,Choice));
            Shot(*FString::Printf(TEXT("%02d-head-class%d-option%d.png"),44+C*13+Choice,C,Choice));
        }else if(Step>=6&&Step<=8) {
            // Keep exposed skin/fur visible while comparing tones. A hooded
            // skull legitimately leaves only a handful of wrist pixels.
            if(Step==6)NativeClick(TEXT("head_0"));
            const int Choice=Step-6;NativeClick(FString::Printf(TEXT("tone_%d"),Choice));
            SmokeCheck(Complexion==Choice,FString::Printf(TEXT("Class %d native tone option %d selects its exact swatch"),C,Choice));
            Shot(*FString::Printf(TEXT("%02d-tone-class%d-option%d.png"),48+C*13+Choice,C,Choice));
        }else if(Step>=9&&Step<=14) {
            const int Choice=Step-9;NativeClick(FString::Printf(TEXT("accent_%d"),Choice));
            SmokeCheck(Accent==Choice,FString::Printf(TEXT("Class %d native cloth option %d selects its exact swatch"),C,Choice));
            Shot(*FString::Printf(TEXT("%02d-cloth-class%d-option%d.png"),51+C*13+Choice,C,Choice));
        }else if(Step==15) {
            NativeClick(TEXT("head_3"));
            NativeClick(TEXT("start"));
            SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Class==static_cast<ClassId>(C)&&Build==1&&Eye==FixedEye
                &&Head==3&&Complexion==2&&Accent==5,FString::Printf(TEXT("Class %d native Start retains the final approved appearance selections"),C));
            FString Bytes;TSharedPtr<FJsonObject> Document;
            const bool Read=FFileHelper::LoadFileToString(Bytes,*SavePath())&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Bytes),Document)&&Document.IsValid();
            SmokeCheck(Read&&Document->GetIntegerField(TEXT("appearanceVersion"))==2&&Document->GetIntegerField(TEXT("head"))==3
                &&Document->GetIntegerField(TEXT("complexion"))==2&&Document->GetIntegerField(TEXT("accent"))==5
                &&Document->GetIntegerField(TEXT("build"))==1&&Document->GetIntegerField(TEXT("eye"))==FixedEye,
                FString::Printf(TEXT("Class %d autosave writes appearance schema two with approved selections"),C));
        }else if(Step==16) {
            Build=0;Eye=0;Head=0;Complexion=0;Accent=0;NativeKey(EKeys::F9);
            SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Class==static_cast<ClassId>(C)&&Build==1&&Eye==FixedEye&&Head==3&&Complexion==2&&Accent==5,
                FString::Printf(TEXT("Class %d native F9 restores all approved appearance choices and fixed eyes"),C));
        }else if(Step==17)NativeKey(EKeys::Escape);
        else if(Step==18)NativeClick(TEXT("main"));
        else NativeClick(TEXT("new"));
        ++SmokeStage;if(SmokeStage==1860) {SmokeStage=3500;SmokeTime=2.9f;}
    }
    else if(SmokeStage>=3500&&SmokeStage<3518&&SmokeTime>3+(SmokeStage-3500)*.22f) {
        const int Step=SmokeStage-3500;
        if(Step<12) {
            const int C=Step/4,Part=Step%4;
            if(Part==0)NativeClick(FString::Printf(TEXT("class%d"),C));
            if(Part==1)NativeClick(FString::Printf(TEXT("head_%d"),C));
            if(Part==2)NativeClick(FString::Printf(TEXT("tone_%d"),C));
            if(Part==3)NativeClick(FString::Printf(TEXT("accent_%d"),C+1));
        }else {
            const int C=(Step-12)%3;NativeClick(FString::Printf(TEXT("class%d"),C));
            SmokeCheck(SelectedClass==C&&Head==C&&Complexion==C&&Accent==C+1,
                FString::Printf(TEXT("Class %d preserves its own head tone and cloth after choosing different options on both other classes"),C));
            for(int I=0;I<3;++I)SmokeCheck(CreationHeads[I]==I&&CreationTones[I]==I&&CreationCloths[I]==I+1,
                FString::Printf(TEXT("Class %d inactive appearance draft remains independent"),I));
        }
        ++SmokeStage;if(SmokeStage==3518){SmokeStage=127;SmokeTime=8.95f;}
    }
    else if(SmokeStage>=200&&SmokeStage<300&&SmokeTime>3+(SmokeStage-200)*.22f) {
        TArray<TPair<ClassId,ActionId>> Actions;
        for(int C=0;C<3;++C)for(ActionId A:ClassActions(static_cast<ClassId>(C),3))Actions.Add({static_cast<ClassId>(C),A});
        const int Step=SmokeStage-200,Index=Step/2;
        if(Index<Actions.Num()) {
            const auto& Entry=Actions[Index];
            if(Step%2==0) {
                // Independent legal fixtures prevent a previous skill's damage
                // or enemy phase from invalidating the next button's test.
                BattleFixture();Combat.SetClass(Entry.Key,TCHAR_TO_UTF8(*CharacterName));Combat.GrantXP(260);SelectedClass=static_cast<int>(Entry.Key);
                Combat.Player.Health=Combat.Player.MaxHealth/2;Combat.Player.Resource=100;
                BloodHistory.Reset();Combat.BeginBattle(ActiveWorldEngagement.Kinds,true);
                NativeKey(EKeys::Two);SmokeCheck(CombatMenu==1,TEXT("Native skill shortcut opens class actions"));
            } else {
                const int Before=Combat.Round;
                NativeClick(FString::Printf(TEXT("action_%d"),static_cast<int>(Entry.Value)));
                const bool HasAnimation=std::any_of(Combat.LastAnimations.begin(),Combat.LastAnimations.end(),[&](const AnimationEvent& A){return A.Actor==-1&&A.Action==Entry.Value;});
                SmokeCheck(Combat.Round==Before+1&&AnimationIndex>=0&&HasAnimation,
                    FString(TEXT("Native class skill spends one turn and queues its own animation: "))+UTF8_TO_TCHAR(ActionName(Entry.Value)));
                AnimationIndex=-1;
            }
        } else if(Step==Actions.Num()*2) {SetScreen(EDemoScreen::Main);}
        else if(Step==Actions.Num()*2+1) {NativeClick(TEXT("new"));SmokeCheck(Screen==EDemoScreen::Creation,TEXT("New Game remains usable after every menu and combat control"));}
        else {
            CharacterName=TEXT("Smoke Condemned");SelectedClass=2;Combat.SetClass(ClassId::Necromancer);Build=1;Accent=2;Eye=3;Head=1;
            Shot(TEXT("02-creation.png"));SmokeStage=2;SmokeTime=4.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=300&&SmokeStage<400&&SmokeTime>3+(SmokeStage-300)*.22f) {
        switch(SmokeStage-300) {
            case 0: SelectedClass=2;BeginCharacter();Flags.Add(TEXT("riot"));EncounterCooldown=100;break;
            case 1: NativeProp(1,"corpse_weapon");SmokeCheck(Flags.Contains(TEXT("weapon")),TEXT("Native corpse interaction acquires the class weapon"));break;
            case 2: NativeProp(1,"corpse_weapon");SmokeCheck(Dialogue.Contains(TEXT("taken the only weapon")),TEXT("Repeated corpse interaction explains the empty body"));break;
            case 3: NativeProp(2,"service_key");SmokeCheck(Flags.Contains(TEXT("service_key"))&&Notes.Contains(TEXT("ledger")),TEXT("Native ledger interaction acquires service key and lore"));break;
            case 4: Combat.Player.Health=1;Combat.Player.Resource=0;Combat.HealingDraughts=0;Combat.ResourceTonics=0;NativeProp(2,"sanctuary");SmokeCheck(Flags.Contains(TEXT("sanctuary_used"))&&Combat.Player.Health==Combat.Player.MaxHealth&&Combat.Player.Resource==Combat.Player.MaxResource&&Combat.HealingDraughts>0&&Combat.ResourceTonics>0,TEXT("Native sanctuary restores health resource and supplies"));break;
            case 5: Combat.Player.Health=1;NativeProp(2,"sanctuary");SmokeCheck(Combat.Player.Health==1&&Dialogue.Contains(TEXT("incense")),TEXT("Sanctuary cannot be farmed after its first use"));Combat.Player.Health=Combat.Player.MaxHealth;break;
            case 6: Combat.HealingDraughts=0;Combat.ResourceTonics=0;NativeProp(3,"armory_chest");SmokeCheck(Flags.Contains(TEXT("armory_chest"))&&Combat.HealingDraughts==2&&Combat.ResourceTonics==1,TEXT("Native armory cache grants equipment and supplies"));break;
            case 7: NativeProp(3,"armory_chest");SmokeCheck(Combat.HealingDraughts==2&&Combat.ResourceTonics==1,TEXT("Armory cache cannot be looted twice"));break;
            case 8: NativeProp(3,"armory_lever");SmokeCheck(Flags.Contains(TEXT("armory_lever")),TEXT("Native armory lever raises the gallery gate"));break;
            case 9: {int N=Combat.HealingDraughts;NativeProp(4,"gallery_key");SmokeCheck(Flags.Contains(TEXT("gallery_key"))&&Notes.Contains(TEXT("surgeon"))&&Combat.HealingDraughts==N+1,TEXT("Native surgeon note grants infirmary key and draught"));break;}
            case 10: {
                int N=Combat.HealingDraughts;NativeProp(4,"gallery_key");SmokeCheck(Combat.HealingDraughts==N,TEXT("Surgeon key supplies cannot be duplicated"));
                for(const TCHAR* Flag:{TEXT("riot"),TEXT("opening_guards_dead"),TEXT("cell_key"),TEXT("cell_open"),TEXT("weapon"),TEXT("service_key"),TEXT("armory_lever")})Flags.Add(Flag);
                for(const TCHAR* Id:{TEXT("passage_prisoner"),TEXT("vigil_guard"),TEXT("armory_undead")})Cleared.Add(Id);
                Combat.Unarmed=false;
                NativeKey(EKeys::J);SmokeCheck(Screen==EDemoScreen::Journal&&Notes.Contains(TEXT("ledger"))&&Notes.Contains(TEXT("surgeon")),
                    TEXT("Native journal opens with both recovered notes for full-length text review"));
                Shot(TEXT("10-journal.png"));break;
            }
            case 11: NativeProp(1,"courier_note");SmokeCheck(Notes.Contains(TEXT("courier_note"))&&!Dialogue.IsEmpty(),TEXT("Native readable object records journal lore"));break;
            case 12: {
                const Person* Listener=nullptr;
                for(int A=1;A<static_cast<int>(WorldRooms().size())&&!Listener;++A) {
                    const Room& Room=WorldRooms()[static_cast<size_t>(A)];
                    for(const Person& P:Room.People) {
                        if(std::any_of(Room.Props.begin(),Room.Props.end(),[&](const Prop& Q){return Q.AtlasCell!=0&&!Q.Hint.empty()&&FVector2D::Distance(FVector2D(P.X,P.Y),FVector2D(Q.X,Q.Y))<2.1;}))continue;
                        if(std::any_of(Room.Encounters.begin(),Room.Encounters.end(),[&](const Malediction::Encounter& E){return E.PersonId.empty()&&!Cleared.Contains(UTF8_TO_TCHAR(E.Id.c_str()))&&FVector2D::Distance(FVector2D(P.X,P.Y),FVector2D(E.X,E.Y))<2.5;}))continue;
                        Area=A;Listener=&P;Position=FVector2D(P.X,P.Y);break;
                    }
                }
                SetScreen(EDemoScreen::Explore);NativeKey(EKeys::E);SmokeCheck(Listener&&Screen==EDemoScreen::Explore&&Speaker==UTF8_TO_TCHAR(Listener->Name.c_str())&&!Dialogue.IsEmpty(),TEXT("Native nearby-person interaction displays their dialogue"));break;
            }
            case 13:
                Area=1;SetScreen(EDemoScreen::Explore);Flags.Remove(TEXT("weapon"));Cleared.Remove(TEXT("passage_prisoner"));
                for(const auto& E:WorldRooms()[1].Encounters)if(E.Id=="passage_prisoner")Position=FVector2D(E.X,E.Y);
                NativeKey(EKeys::E);SmokeCheck(Screen==EDemoScreen::Combat&&Combat.Unarmed&&Toast.Contains(TEXT("primary weapon")),TEXT("Unarmed player can enter a real encounter with a clear primary-weapon and innate-power explanation"));break;
            case 14: SetScreen(EDemoScreen::Explore);Position=FVector2D(50.7,18.5);NativeKey(EKeys::E);SmokeCheck(Area==2&&!Flags.Contains(TEXT("weapon"))&&!Cleared.Contains(TEXT("passage_prisoner")),TEXT("Ordinary doorway permits bypassing a fight and weapon pickup"));break;
            case 15: Flags.Add(TEXT("weapon"));Cleared.Add(TEXT("passage_prisoner"));Area=1;Position=FVector2D(50.7,18.5);NativeKey(EKeys::E);SmokeCheck(Area==2,TEXT("Native doorway interaction enters unlocked area"));break;
            case 16: NativeProp(5,"boss_exit");SmokeCheck(Screen==EDemoScreen::Explore&&Toast.Contains(TEXT("Unbound")),TEXT("Boss exit remains blocked before victory"));break;
            case 17: Cleared.Add(TEXT("unbound"));NativeProp(5,"boss_exit");SmokeCheck(Screen==EDemoScreen::Ending&&Flags.Contains(TEXT("escaped")),TEXT("Native boss exit interaction reaches the ending after victory"));break;
            case 18: BattleFixture();Combat.SetClass(ClassId::Necromancer);BloodHistory.Reset();Combat.BeginBattle(ActiveWorldEngagement.Kinds,false);Combat.Player.Resource=0;NativeKey(EKeys::Two);break;
            case 19: Toast.Empty();NativeClick(TEXT("action_11"));SmokeCheck(Combat.Round==0&&!Toast.IsEmpty(),TEXT("Locked high-level class power explains its unavailable state"));break;
            case 20: Toast.Empty();NativeClick(TEXT("action_7"));SmokeCheck(Combat.Round==0&&Combat.Player.Resource==0&&!Toast.IsEmpty(),TEXT("Insufficient-resource skill cannot spend a turn"));NativeKey(EKeys::Escape);NativeKey(EKeys::Four);Combat.HealingDraughts=0;Combat.ResourceTonics=0;break;
            case 21: NativeClick(TEXT("action_13"));SmokeCheck(Combat.Round==0&&Combat.HealingDraughts==0,TEXT("Empty healing item cannot spend a turn"));break;
            case 22: NativeClick(TEXT("action_14"));SmokeCheck(Combat.Round==0&&Combat.ResourceTonics==0,TEXT("Empty resource item cannot spend a turn"));break;
            case 23: SetScreen(EDemoScreen::Main);SmokeStage=900;SmokeTime=2.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=900&&SmokeStage<921&&SmokeTime>3+(SmokeStage-900)*.22f) {
        const int Class=(SmokeStage-900)/7,Step=(SmokeStage-900)%7;
        if(Step==0)SetScreen(EDemoScreen::Main);
        else if(Step==1)NativeClick(TEXT("new"));
        else if(Step==2)NativeClick(FString::Printf(TEXT("class%d"),Class));
        else if(Step==3)NativeClick(TEXT("start"));
        else if(Step==4) {
            SmokeCheck(Screen==EDemoScreen::Explore&&static_cast<int>(Combat.Class)==Class&&Combat.Unarmed&&!Flags.Contains(TEXT("weapon")),
                FString(TEXT("Native new/class/start enters an unarmed world: "))+UTF8_TO_TCHAR(ClassName(static_cast<ClassId>(Class))));
            static const TCHAR* Names[]={TEXT("33-spawn-vampire-unarmed.png"),TEXT("34-spawn-werewolf-unarmed.png"),TEXT("35-spawn-necromancer-unarmed.png")};Shot(Names[Class]);
        }else if(Step==5) {
            NativeKey(EKeys::F);SmokeCheck(Screen==EDemoScreen::Explore&&!Toast.IsEmpty(),TEXT("Native F cannot attack through the locked starting cell"));
        }
        if(SmokeStage==920) {SmokeStage=950;SmokeTime=13.9f;return;}
        ++SmokeStage;
    }
    else if(SmokeStage>=950&&SmokeStage<1500&&SmokeTime>14+(SmokeStage-950)*.22f) {
        static TSet<int> CombatStagesCaptured;
        TArray<TPair<int,const Person*>> Hostiles;int HostilePopulation=0;
        for(int A=0;A<static_cast<int>(WorldRooms().size());++A)for(const Person& P:WorldRooms()[static_cast<size_t>(A)].People)
            if(HostilePerson(P)) {
                ++HostilePopulation;
                // The opening creature permanently kills these three before
                // the player can unlock the cell. Do not resurrect them merely
                // to claim native entry coverage for an impossible game state.
                if(A==0&&(P.Name=="Gaoler Brack"||P.Name=="Gaoler Hobb"||P.Name=="Gaoler Rusk"))continue;
                Hostiles.Add({A,&P});
            }
        const int Index=(SmokeStage-950)/2;
        if(Index>=Hostiles.Num()) {SmokeCheck(HostilePopulation==36&&Hostiles.Num()==33,TEXT("All thirty-three surviving ambient hostiles receive native F entry tests; three opening guards remain scripted deaths"));SmokeStage=1600;SmokeTime=25.9f;return;}
        const int A=Hostiles[Index].Key;const Person& Person=*Hostiles[Index].Value;const Room& Room=WorldRooms()[static_cast<size_t>(A)];
        const Malediction::Encounter* Entry=PersonEncounter(Room,Person);
        if((SmokeStage-950)%2==0) {
            Area=A;EncounterCooldown=100;Flags.Add(TEXT("riot"));Flags.Add(TEXT("opening_guards_dead"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;Combat.Player.Health=Combat.Player.MaxHealth;
            // Isolate each real encounter so a colocated route marker cannot
            // steal the F selection from the ambient NPC under test.
            for(const auto& E:Room.Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));
            if(Entry)Cleared.Remove(UTF8_TO_TCHAR(Entry->Id.c_str()));
            Position=FVector2D(Person.X,Person.Y);Camera=Position;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);
            SmokeCheck(Entry&&Entry->Id==Person.Id&&Entry->Optional&&Walkable(Person.X,Person.Y),
                FString(TEXT("Attackable ambient NPC has a persistent reachable identity: "))+UTF8_TO_TCHAR(Person.Name.c_str()));
        }else {
            NativeKey(EKeys::F);
            SmokeCheck(Entry&&Screen==EDemoScreen::Combat&&ActiveEncounter==UTF8_TO_TCHAR(Entry->Id.c_str())
                &&Combat.Unarmed&&!Combat.Enemies.empty()&&Combat.Enemies.front().Name==Person.Name,
                FString(TEXT("Native F starts the exact named unarmed NPC fight: "))+UTF8_TO_TCHAR(Person.Name.c_str()));
            if(Screen==EDemoScreen::Combat&&A>0&&A<5&&!CombatStagesCaptured.Contains(A)) {
                static const TCHAR* Names[]={TEXT("36-combat-passage.png"),TEXT("37-combat-vigil.png"),TEXT("38-combat-armory.png"),TEXT("39-combat-gallery.png")};
                Shot(Names[A-1]);CombatStagesCaptured.Add(A);
            }
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=1600&&SmokeStage<1620&&SmokeTime>26+(SmokeStage-1600)*.22f) {
        static FString PersistentNPC;
        static float FistStarted=0;
        auto PrepareNPC=[&](bool Friendly,bool ClearTarget=false,bool AvoidInteractables=false) {
            Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;EncounterCooldown=100;AnimationIndex=-1;
            for(int A=0;A<static_cast<int>(WorldRooms().size());++A) {
                const Room& Room=WorldRooms()[static_cast<size_t>(A)];
                for(const Person& P:Room.People) {
                    if(A==0&&(P.Name=="Gaoler Brack"||P.Name=="Gaoler Hobb"||P.Name=="Gaoler Rusk"))continue;
                    if(HostilePerson(P)==Friendly||!IsWalkable(Room,static_cast<int>(P.X),static_cast<int>(P.Y)))continue;
                    if(AvoidInteractables&&std::any_of(Room.Props.begin(),Room.Props.end(),[&](const Prop& Prop){return Prop.AtlasCell!=0&&!Prop.Hint.empty()&&FVector2D::Distance(FVector2D(P.X,P.Y),FVector2D(Prop.X,Prop.Y))<2.1;}))continue;
                    if(AvoidInteractables&&std::any_of(Room.Encounters.begin(),Room.Encounters.end(),[&](const Malediction::Encounter& E){return E.PersonId.empty()&&!Cleared.Contains(UTF8_TO_TCHAR(E.Id.c_str()))&&FVector2D::Distance(FVector2D(P.X,P.Y),FVector2D(E.X,E.Y))<2.5;}))continue;
                    Area=A;for(const auto& E:Room.Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));
                    if(!ClearTarget)Cleared.Remove(UTF8_TO_TCHAR(P.Id.c_str()));
                    Position=FVector2D(P.X,P.Y);Camera=Position;PersistentNPC=UTF8_TO_TCHAR(P.Id.c_str());SetScreen(EDemoScreen::Explore);return &P;
                }
            }
            return static_cast<const Person*>(nullptr);
        };
        switch(SmokeStage-1600) {
            case 0: {
                bool Found=false;Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
                for(int A=0;A<static_cast<int>(WorldRooms().size())&&!Found;++A) {
                    const Room& Room=WorldRooms()[static_cast<size_t>(A)];
                    for(const auto& E:Room.Encounters) {
                        if(Found)break;
                        // Use a fixed authored encounter for a stable occlusion
                        // regression; a patrolling person's LOS changes over time.
                        if(!E.PersonId.empty())continue;
                        // Furniture can occlude a short ray between otherwise
                        // walkable sub-tile points; tile-centre sampling misses
                        // those real reachable positions.
                        for(int Y=FMath::FloorToInt(E.Y*10)-26;Y<=FMath::FloorToInt(E.Y*10)+26&&!Found;++Y)for(int X=FMath::FloorToInt(E.X*10)-26;X<=FMath::FloorToInt(E.X*10)+26&&!Found;++X) {
                            const float PX=X/10.f,PY=Y/10.f;Area=A;
                            if(!Walkable(PX,PY)||FVector2D::Distance(FVector2D(PX,PY),FVector2D(E.X,E.Y))>=2.6
                                ||HasInteractionLine(Room,PX,PY,E.X,E.Y,true))continue;
                            for(const auto& Other:Room.Encounters)Cleared.Add(UTF8_TO_TCHAR(Other.Id.c_str()));
                            Cleared.Remove(UTF8_TO_TCHAR(E.Id.c_str()));Position=FVector2D(PX,PY);Camera=Position;Found=true;
                        }
                    }
                }
                SmokeCheck(Found,TEXT("Blocked line-of-sight fixture is walkable and within the actual attack reach"));
                UE_LOG(LogTemp,Display,TEXT("MALEDICTION BLOCKED INTERACTION FIXTURE: area=%d position=%s valid=%d"),Area,*Position.ToString(),Found);
                NativeKey(EKeys::F);SmokeCheck(Screen==EDemoScreen::Explore&&!Toast.IsEmpty(),TEXT("Native F cannot start a nearby encounter through blocking geometry"));break;
            }
            case 1: {
                const Person* P=PrepareNPC(false);bool Found=false;
                if(P)for(int Y=2;Y<WorldRooms()[static_cast<size_t>(Area)].Height-2&&!Found;++Y)for(int X=2;X<WorldRooms()[static_cast<size_t>(Area)].Width-2&&!Found;++X)
                    if(Walkable(X+.5f,Y+.5f)&&FVector2D::Distance(FVector2D(X+.5f,Y+.5f),FVector2D(P->X,P->Y))>8) {Position=FVector2D(X+.5f,Y+.5f);Camera=Position;Found=true;}
                NativeKey(EKeys::F);SmokeCheck(Found&&Screen==EDemoScreen::Explore&&!Toast.IsEmpty(),TEXT("Native F explains that a distant hostile is out of reach"));break;
            }
            case 2: {
                const Person* P=PrepareNPC(true,true,true);NativeKey(EKeys::E);
                SmokeCheck(P&&Screen==EDemoScreen::Explore&&Speaker==UTF8_TO_TCHAR(P->Name.c_str())&&!Dialogue.IsEmpty(),TEXT("Native E preserves a nearby friendly survivor's dialogue"));
                NativeKey(EKeys::F);SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Native F does not turn a friendly survivor into an enemy"));break;
            }
            case 3: {
                const Person* P=PrepareNPC(false,false,true);NativeKey(EKeys::E);
                SmokeCheck(P&&Screen==EDemoScreen::Explore&&Speaker==UTF8_TO_TCHAR(P->Name.c_str()),TEXT("Native E talks to a hostile before deciding to fight"));
                NativeKey(EKeys::Gamepad_FaceButton_Left);SmokeCheck(Screen==EDemoScreen::Combat&&ActiveEncounter==PersistentNPC,TEXT("Native controller X starts the reachable ambient fight"));break;
            }
            case 4:
                SmokeCheck(PrepareNPC(false)!=nullptr,TEXT("Mouse fight fixture has a live reachable hostile"));
                SmokeStage=1900;SmokeTime=2.9f;return;
            case 5: NativeClick(TEXT("fight_nearby"));SmokeCheck(Screen==EDemoScreen::Combat&&ActiveEncounter==PersistentNPC&&Combat.Unarmed,TEXT("Rendered Fight nearby mouse button starts an unarmed fight"));break;
            case 6: NativeClick(TEXT("skills"));break;
            case 7: {
                Toast.Empty();const auto Actions=ClassActions(Combat.Class,Combat.Player.Level);
                const ActionId A=Actions.front();NativeClick(FString::Printf(TEXT("action_%d"),static_cast<int>(A)));
                SmokeCheck(Combat.Round==1&&AnimationIndex>=0&&Combat.Unarmed&&!Combat.LastAnimations.empty()&&Combat.LastAnimations.front().Action==A,TEXT("Innate class power remains usable without the primary weapon and spends exactly one turn"));
                AnimationIndex=-1;Combat.BeginBattle(ActiveWorldEngagement.Kinds);Combat.Player.Health=Combat.Player.MaxHealth;Combat.Player.Resource=Combat.Player.MaxResource;
                DisplayHP=Combat.Player.Health;DisplayResource=Combat.Player.Resource;EnemyDisplayHP={static_cast<float>(Combat.Enemies.front().Health)};CombatMenu=0;break;
            }
            case 8: {
                Combat.Enemies.front().Health=1;EnemyDisplayHP[0]=1;Combat.Player.Health=Combat.Player.MaxHealth;DisplayHP=Combat.Player.Health;
                NativeClick(TEXT("attack"));NativeKey(EKeys::One);FistStarted=SmokeTime;
                SmokeCheck(Combat.Won()&&Combat.Round==1&&std::any_of(Combat.LastAnimations.begin(),Combat.LastAnimations.end(),[](const AnimationEvent& E){return E.Type==AnimationId::UnarmedStrike;}),
                    TEXT("Native unarmed Attack spends one turn and queues a fist-only victory"));break;
            }
            case 9:
                if(Screen==EDemoScreen::Combat&&SmokeTime-FistStarted<10)return;
                SmokeCheck(Screen==EDemoScreen::Explore&&AnimationIndex<0&&Cleared.Contains(PersistentNPC)&&Toast.Contains(TEXT("Victory")),TEXT("Natural fist queue finishes and persists the defeated named NPC with reward feedback"));break;
            case 10: NativeKey(EKeys::F5);SmokeCheck(IFileManager::Get().FileExists(*SavePath()),TEXT("Native F5 saves ambient-NPC defeat and unarmed equipment state"));break;
            case 11:
                Cleared.Remove(PersistentNPC);Flags.Add(TEXT("weapon"));Combat.Unarmed=false;NativeKey(EKeys::F9);
                SmokeCheck(Screen==EDemoScreen::Explore&&Cleared.Contains(PersistentNPC)&&Combat.Unarmed&&!Flags.Contains(TEXT("weapon")),TEXT("Native F9 reload restores ambient defeat and unarmed equipment state"));break;
            case 12: NativeKey(EKeys::F);SmokeCheck(Screen==EDemoScreen::Explore,TEXT("A saved defeated ambient NPC cannot be fought again"));break;
            case 13: NativeProp(1,"corpse_weapon");SmokeCheck(Flags.Contains(TEXT("weapon"))&&!Combat.Unarmed,TEXT("Native corpse pickup replaces fists with the equipped class weapon"));break;
            case 14:
                BattleFixture();NativeKey(EKeys::Two);break;
            case 15:
                NativeClick(TEXT("action_7"));SmokeCheck(Combat.Round==1&&AnimationIndex>=0&&!Combat.Unarmed,TEXT("Innate class power also works with the primary weapon through the native skill button"));break;
            case 16: AnimationIndex=-1;SmokeStage=700;SmokeTime=2.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=1900&&SmokeStage<1910&&SmokeTime>3+(SmokeStage-1900)*.22f) {
        auto ModalHasNoFight=[&](EDemoScreen Expected,const TCHAR* Name) {
            const bool NoFight=!Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("fight_nearby");});
            NativeKey(EKeys::F);
            SmokeCheck(NoFight&&Screen==Expected,FString(TEXT("Nearby hostile stays inactive behind the rendered "))+Name+TEXT(" overlay"));
        };
        switch(SmokeStage-1900) {
            case 0: NativeKey(EKeys::Escape);break;
            case 1: ModalHasNoFight(EDemoScreen::Pause,TEXT("Pause"));NativeClick(TEXT("inventory"));break;
            case 2: ModalHasNoFight(EDemoScreen::Inventory,TEXT("Inventory"));NativeKey(EKeys::Escape);break;
            case 3: NativeKey(EKeys::J);break;
            case 4: ModalHasNoFight(EDemoScreen::Journal,TEXT("Journal"));NativeKey(EKeys::Escape);break;
            case 5: NativeKey(EKeys::Escape);break;
            case 6: NativeClick(TEXT("settings"));break;
            case 7: ModalHasNoFight(EDemoScreen::Settings,TEXT("Settings"));NativeClick(TEXT("back"));break;
            case 8: ModalHasNoFight(EDemoScreen::Pause,TEXT("returned Pause"));NativeClick(TEXT("resume"));break;
            case 9:
                SmokeCheck(Screen==EDemoScreen::Explore&&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("fight_nearby");}),
                    TEXT("Returning from nearby-hostile overlays restores the rendered exploration fight control"));
                SmokeStage=1605;SmokeTime=27.05f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage==700&&SmokeTime>3) {
        Area=0;EncounterCooldown=100;SetScreen(EDemoScreen::Explore);bool Found=false;
        const Room& Room=WorldRooms()[0];
        for(int Y=2;Y<Room.Height-2&&!Found;++Y)for(int X=2;X<Room.Width-2&&!Found;++X) {
            const float PX=X+.191f,PY=Y+.5f;
            if(Walkable(PX,PY)&&!Walkable(PX-.03f,PY)) {Position=WallPosition=FVector2D(PX,PY);Camera=Position;Found=true;}
        }
        SmokeCheck(Found,TEXT("Wall collision fixture starts on walkable ground beside a blocking wall"));
        FootstepTime=0;WallFootstepTimestamp=LastSoundTime.FindRef(TEXT("footstep_stone"));WallGaitDistance=PlayerGait.Distance;
        // Screen(-1,-.5) becomes pure logical-world west under the inverse;
        // analog engine Y is positive upward, hence +.5 on that key.
        NativeProcessedAnalog(EKeys::Gamepad_LeftX,-1.f);NativeProcessedAnalog(EKeys::Gamepad_LeftY,.5f);SmokeStage=701;
    }
    else if(SmokeStage==701&&SmokeTime>3.8f) {
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION WALL AXES: processed=%f,%f position=%s start=%s"),GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftY),*Position.ToString(),*WallPosition.ToString());
        const float AxisX=GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),AxisY=GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
        SmokeCheck(AxisX<-.9f&&FMath::Abs(AxisX+2*AxisY)<.01f,TEXT("Native blocked-wall fixture retains the intended processed world-west stick direction"));
        SmokeCheck(!Moving&&FVector2D::Distance(Position,WallPosition)<.01,TEXT("Holding movement into a wall remains stationary across live input ticks"));
        SmokeCheck(FMath::Abs(PlayerGait.Distance-WallGaitDistance)<.00001,TEXT("Blocked native movement preserves the accepted-distance gait clock instead of walking in place"));
        SmokeCheck(FootstepTime==0&&LastSoundTime.FindRef(TEXT("footstep_stone"))==WallFootstepTimestamp,TEXT("Blocked movement does not trigger a footstep sound"));
        Area=3;BoundaryHadLever=Flags.Contains(TEXT("armory_lever"));Flags.Remove(TEXT("armory_lever"));EncounterCooldown=100;Position=WallPosition=FVector2D(50.8,18.5);Camera=Position;
        SmokeCheck(Walkable(static_cast<float>(Position.X),static_cast<float>(Position.Y))&&!DoorReason().IsEmpty(),TEXT("Locked exit fixture starts on the clear legal threshold with its real lever lock"));
        WallGaitDistance=PlayerGait.Distance;WallFootstepTimestamp=LastSoundTime.FindRef(TEXT("footstep_stone"));
        NativeProcessedAnalog(EKeys::Gamepad_LeftX,1.f);NativeProcessedAnalog(EKeys::Gamepad_LeftY,-.5f);SmokeStage=702;
    }
    else if(SmokeStage==702&&SmokeTime>4.4f) {
        SmokeCheck(Area==3&&!Moving&&FVector2D::Distance(Position,WallPosition)<.0001&&FMath::Abs(PlayerGait.Distance-WallGaitDistance)<.00001,
            TEXT("Holding movement across a locked exit rejects the step before position, movement state and distance gait advance"));
        SmokeCheck(FootstepTime==0&&LastSoundTime.FindRef(TEXT("footstep_stone"))==WallFootstepTimestamp,TEXT("Locked exit movement cannot accumulate a walking-in-place footstep"));
        Flags.Add(TEXT("armory_lever"));SmokeStage=703;
    }
    else if(SmokeStage==703&&SmokeTime>4.8f) {
        SmokeCheck(Area==4&&Screen==EDemoScreen::Explore,TEXT("The same native held direction crosses the exit after the real lever unlocks it"));
        if(!BoundaryHadLever)Flags.Remove(TEXT("armory_lever"));
        NativeAnalog(EKeys::Gamepad_LeftX,0.f);NativeAnalog(EKeys::Gamepad_LeftY,0.f);SmokeStage=400;SmokeTime=2.9f;
    }
    else if(SmokeStage>=400&&SmokeStage<500&&SmokeTime>3+(SmokeStage-400)*.22f) {
        // Verify the text actually submitted by DrawCombat. Target buttons
        // precede skill buttons, so raw focus indexes cannot select the text.
        switch(SmokeStage-400) {
            case 0: BattleFixture();NativeKey(EKeys::Two);break;
            case 1: NativeClick(TEXT("target_0"),false);NativeSelect(TEXT("action_7"),false);break;
            case 2: SmokeCheck(CombatDescription==UTF8_TO_TCHAR(ActionDescription(ActionId::SoulBolt)),TEXT("Keyboard focus describes Soul Bolt after target-button prefix"));NativeSelect(TEXT("action_10"),false);break;
            case 3: SmokeCheck(CombatDescription==UTF8_TO_TCHAR(ActionDescription(ActionId::SoulShackle)),TEXT("Keyboard focus describes the selected later class skill"));Shot(TEXT("21-skills.png"));break;
            case 4: NativeClick(TEXT("action_9"),false);break;
            case 5: {FVector2D Pointer;ViewportClient->GetMousePosition(Pointer);UE_LOG(LogTemp,Display,TEXT("MALEDICTION HOVER: pointer=%s mouseNavigation=%d focus=%d description=%s"),*Pointer.ToString(),MouseNavigation,Focus,*CombatDescription);SmokeCheck(CombatDescription==UTF8_TO_TCHAR(ActionDescription(ActionId::GraveDrain)),TEXT("Mouse hover describes Grave Drain instead of stale keyboard focus"));NativeClick(TEXT("combatback"));break;}
            case 6: NativeKey(EKeys::Four);break;
            case 7: NativeSelect(TEXT("action_14"),false);break;
            case 8: SmokeCheck(CombatDescription==UTF8_TO_TCHAR(ActionDescription(ActionId::ResourceTonic)),TEXT("Keyboard focus describes resource tonic after target-button prefix"));Shot(TEXT("22-items.png"));break;
            case 9: NativeClick(TEXT("action_13"),false);break;
            case 10: {FVector2D Pointer;ViewportClient->GetMousePosition(Pointer);UE_LOG(LogTemp,Display,TEXT("MALEDICTION HOVER: pointer=%s mouseNavigation=%d focus=%d description=%s"),*Pointer.ToString(),MouseNavigation,Focus,*CombatDescription);SmokeCheck(CombatDescription==UTF8_TO_TCHAR(ActionDescription(ActionId::HealingDraught)),TEXT("Mouse hover describes healing draught instead of stale keyboard focus"));HeldHover.Empty();SmokeStage=3200;SmokeTime=0;return;}
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=3200&&SmokeStage<=3205) {
        auto SameStain=[](const CombatGroundStain& A,const CombatGroundStain& B) {
            return A.X==B.X&&A.Y==B.Y&&A.Radius==B.Radius&&A.Shade==B.Shade&&A.Rotation==B.Rotation;
        };
        auto FirstTurnRetained=[&]() {
            const auto& Current=BloodHistory.Stains();
            return !FirstTurnBlood.empty()&&Current.size()>=FirstTurnBlood.size()
                &&std::equal(FirstTurnBlood.begin(),FirstTurnBlood.end(),Current.begin(),SameStain);
        };
        if(SmokeStage==3200) {
            BattleFixture();Flags.Remove(TEXT("ranged"));ReducedMotion=false;
            for(auto& Enemy:Combat.Enemies)Enemy.Health=Enemy.MaxHealth=240;
            EnemyDisplayHP.Empty();for(const auto& Enemy:Combat.Enemies)EnemyDisplayHP.Add(static_cast<float>(Enemy.Health));
            FirstTurnBlood.clear();RetainedBloodDuringSecondAction=false;
            BloodHistoryReview=MakeShared<FJsonObject>();
            BloodHistoryReview->SetStringField(TEXT("scope"),TEXT("Two native viewport Attack clicks, naturally completed queues, real retained-ground texture submissions and a new Encounter boundary. No screenshot pixel claim."));
            BloodHistoryReview->SetNumberField(TEXT("capacity"),static_cast<int>(CombatBloodHistory::Capacity));
            SmokeCheck(BloodHistory.Stains().empty(),TEXT("A fresh native combat fixture starts without old encounter stains"));
            SmokeStage=3201;SmokeTime=0;
        }else if(SmokeStage==3201&&SmokeTime>.15f) {
            NativeClick(TEXT("attack"));NativeKey(EKeys::One);
            SmokeCheck(Combat.Round==1&&AnimationIndex>=0,TEXT("Native Attack starts the first complete blood-history turn"));
            SmokeStage=3202;SmokeTime=0;
        }else if(SmokeStage==3202) {
            if((AnimationIndex>=0||!BloodHistory.IsArchived(1)||CombatRenderWitness.HistoricalBloodStains<=0)&&SmokeTime<15.f)return;
            FirstTurnBlood=BloodHistory.Stains();
            BloodHistoryReview->SetNumberField(TEXT("firstTurnStains"),static_cast<int>(FirstTurnBlood.size()));
            BloodHistoryReview->SetNumberField(TEXT("firstTurnRenderedHistory"),CombatRenderWitness.HistoricalBloodStains);
            SmokeCheck(AnimationIndex<0&&BloodHistory.IsArchived(1)&&!FirstTurnBlood.empty(),TEXT("The naturally completed first turn archives its landed blood"));
            SmokeCheck(CombatRenderWitness.HistoricalBloodStains==static_cast<int>(FirstTurnBlood.size())&&CombatRenderWitness.HistoricalBloodStains>0,
                TEXT("The idle combat renderer submits the first turn's retained stain textures"));
            NativeClick(TEXT("attack"));NativeKey(EKeys::One);
            SmokeCheck(Combat.Round==2&&AnimationIndex>=0&&FirstTurnRetained(),TEXT("A second native Attack replaces the animation queue while preserving earlier ground blood"));
            SmokeStage=3203;SmokeTime=0;
        }else if(SmokeStage==3203) {
            if(AnimationIndex>=0&&FirstTurnRetained()&&CombatRenderWitness.HistoricalBloodStains==static_cast<int>(FirstTurnBlood.size()))RetainedBloodDuringSecondAction=true;
            if((AnimationIndex>=0||!BloodHistory.IsArchived(2))&&SmokeTime<15.f)return;
            SmokeCheck(RetainedBloodDuringSecondAction,TEXT("Earlier ground stains remain actually rendered during the next live animation queue"));
            BloodHistoryReview->SetBoolField(TEXT("oldMarksRetainedDuringSecondQueue"),RetainedBloodDuringSecondAction);
            BloodHistoryReview->SetNumberField(TEXT("secondTurnStains"),static_cast<int>(BloodHistory.Stains().size()));
            BloodHistoryReview->SetBoolField(TEXT("firstTurnExactMarksRetained"),FirstTurnRetained());
            SmokeCheck(AnimationIndex<0&&BloodHistory.IsArchived(2)&&FirstTurnRetained()&&BloodHistory.Stains().size()>FirstTurnBlood.size()
                &&BloodHistory.Stains().size()<=CombatBloodHistory::Capacity,TEXT("Two naturally completed turns retain old exact marks and bounded new marks together"));
            SmokeStage=3204;SmokeTime=0;
        }else if(SmokeStage==3204&&SmokeTime>.15f) {
            SmokeCheck(CombatRenderWitness.HistoricalBloodStains==static_cast<int>(BloodHistory.Stains().size()),TEXT("The post-second-turn draw contains the complete retained ground history"));
            BloodHistoryReview->SetNumberField(TEXT("secondTurnRenderedHistory"),CombatRenderWitness.HistoricalBloodStains);
            const auto& Entry=WorldRooms()[1].Encounters.front();Area=1;Cleared.Remove(UTF8_TO_TCHAR(Entry.Id.c_str()));
            SetScreen(EDemoScreen::Explore);Encounter(Entry);
            SmokeCheck(Screen==EDemoScreen::Combat&&Combat.Round==0&&BloodHistory.Stains().empty()&&!BloodHistory.IsArchived(1),
                TEXT("The real new-Encounter path clears both old stains and turn archive bookkeeping"));
            SmokeStage=3205;SmokeTime=0;
        }else if(SmokeStage==3205&&SmokeTime>.15f) {
            SmokeCheck(CombatRenderWitness.HistoricalBloodStains==0&&CombatRenderWitness.BloodStainCount==0,
                TEXT("The next encounter's actual combat draw contains no leaked ground blood"));
            BloodHistoryReview->SetNumberField(TEXT("newEncounterStains"),static_cast<int>(BloodHistory.Stains().size()));
            BloodHistoryReview->SetNumberField(TEXT("newEncounterRenderedHistory"),CombatRenderWitness.HistoricalBloodStains);
            BloodHistoryReview->SetNumberField(TEXT("newEncounterRenderedAllGround"),CombatRenderWitness.BloodStainCount);
            SetScreen(EDemoScreen::Main);SmokeStage=3300;SmokeTime=2.9f;
        }
    }
    else if(SmokeStage>=3300&&SmokeStage<3333&&SmokeTime>3+(SmokeStage-3300)*.22f) {
        const int Class=(SmokeStage-3300)/11,Step=(SmokeStage-3300)%11;
        switch(Step) {
        case 0:
            BattleFixture();Combat.SetClass(static_cast<ClassId>(Class));Combat.GrantXP(260);SelectedClass=Class;
            BloodHistory.Reset();Combat.BeginBattle({EnemyKind::Guard});Combat.Enemies[0].Health=Combat.Enemies[0].MaxHealth=500;
            Flags.Add(TEXT("weapon"));Flags.Remove(TEXT("armory_chest"));Flags.Remove(TEXT("ranged"));Combat.HasRangedWeapon=false;
            DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);
            EnemyDisplayHP={500.f};Dialogue.Empty();Speaker.Empty();DialogueTime=0;
            AnimationIndex=-1;CombatMenu=0;SetScreen(EDemoScreen::Combat);break;
        case 1: NativeClick(TEXT("attack"));SmokeCheck(CombatMenu==3&&Combat.Round==0,TEXT("Attack opens its real choice submenu without spending a turn"));break;
        case 2: {
            SmokeCheck(Buttons.Num()==4&&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("melee");})
                &&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("ranged")&&!B.Enabled;})
                &&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("combatback");}),TEXT("Rendered Attack submenu offers Normal, locked Ranged and Back beside its target"));
            Shot(*FString::Printf(TEXT("%02d-attack-options-class%d.png"),93+Class,Class));
            Toast.Empty();NativeClick(TEXT("ranged"));SmokeCheck(Combat.Round==0&&Toast.Contains(TEXT("Armory")),TEXT("Missing ranged equipment explains the requirement and consumes no action"));break;}
        case 3: NativeClick(TEXT("combatback"));SmokeCheck(CombatMenu==0&&Combat.Round==0,TEXT("Attack Back returns without taking an action"));break;
        case 4: NativeKey(EKeys::One);SmokeCheck(CombatMenu==3&&Combat.Round==0,TEXT("Main shortcut One opens attack choices without acting"));break;
        case 5: NativeClick(TEXT("melee"));SmokeCheck(Combat.Round==1&&AnimationIndex>=0&&!Combat.LastAnimations.empty()&&Combat.LastAnimations.front().Action==ActionId::Attack,TEXT("Normal melee selection resolves exactly one real action"));AnimationIndex=-1;Combat.Player.Health=Combat.Player.MaxHealth;break;
        case 6: Flags.Add(TEXT("armory_chest"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;Combat.HasRangedWeapon=true;NativeClick(TEXT("attack"));break;
        case 7: NativeClick(TEXT("ranged"));SmokeCheck(Combat.Round==2&&AnimationIndex>=0&&Combat.Unarmed&&!Combat.LastAnimations.empty()&&Combat.LastAnimations.front().Action==ActionId::RangedAttack,TEXT("Acquired secondary ranged weapon works while the primary weapon remains missing and consumes one real action"));AnimationIndex=-1;Combat.Player.Health=Combat.Player.MaxHealth;break;
        case 8: Flags.Add(TEXT("ranged"));NativeKey(EKeys::One);break;
        case 9: NativeKey(EKeys::One);SmokeCheck(Combat.Round==3&&!Combat.LastAnimations.empty()&&Combat.LastAnimations.front().Action==ActionId::Attack,TEXT("Normal selection remains melee even when the inventory readied visual is ranged"));AnimationIndex=-1;break;
        case 10: SetScreen(EDemoScreen::Main);break;
        }
        ++SmokeStage;if(SmokeStage==3333){SmokeStage=3400;SmokeTime=2.9f;}
    }
    else if(SmokeStage>=3400&&SmokeStage<3410&&SmokeTime>3+(SmokeStage-3400)*.25f) {
        const auto& Entry=WorldRooms()[1].Encounters.front();const FString Id=UTF8_TO_TCHAR(Entry.Id.c_str());
        switch(SmokeStage-3400) {
        case 0:
            Area=1;for(const auto& E:WorldRooms()[1].Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));Cleared.Remove(Id);
            Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_open"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;Combat.Player.Health=Combat.Player.MaxHealth;
            Position=FVector2D(Entry.X,Entry.Y);Camera=Position;AnimationIndex=-1;EncounterCooldown=5;SetScreen(EDemoScreen::Explore);break;
        case 1: SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Stationary nearby hostile respects an active encounter grace period"));EncounterCooldown=0;break;
        case 2:
            SmokeCheck(Screen==EDemoScreen::Combat&&ActiveEncounter==Id&&Combat.Unarmed&&Combat.CanUse(ActionId::Flee),TEXT("Stationary proximity engages the actual hostile without a weapon or interaction key and permits fleeing"));
            NativeClick(TEXT("flee"));AnimationIndex=-1;FinishBattle();break;
        case 3: SmokeCheck(Screen==EDemoScreen::Explore&&EncounterCooldown>0,TEXT("Flee grants real grace rather than immediately re-engaging the nearby hostile"));Cleared.Add(Id);EncounterCooldown=0;break;
        case 4: SmokeCheck(Screen==EDemoScreen::Explore,TEXT("A cleared hostile cannot automatically engage again"));Cleared.Remove(Id);Flags.Remove(TEXT("cell_open"));break;
        case 5: SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Automatic hostile engagement waits until the opening cell has been unlocked"));Flags.Add(TEXT("cell_open"));EncounterCooldown=0;break;
        case 6: SmokeCheck(Screen==EDemoScreen::Combat&&ActiveEncounter==Id,TEXT("Unlocking the opening enables normal stationary hostile engagement"));AnimationIndex=-1;SetScreen(EDemoScreen::Main);break;
        case 7: {
            Area=1;Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_open"));EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
            const Room& Room=WorldRooms()[1];const float PreviousClock=Time;Time=0;
            for(const auto& E:Room.Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));
            bool Valid=false;
            for(const Person& P:Room.People)if(P.Id=="npc_cold_passage_transport_gaoler") {
                const auto Motion=SampleWorldPerson(Room,P,0,ReducedMotion);
                Position=FVector2D(37.1,12.9);Camera=Position;
                Valid=Walkable(37.1f,12.9f)&&FVector2D::Distance(Position,FVector2D(Motion.X,Motion.Y))<1.65f
                    &&!HasInteractionLine(Room,37.1f,12.9f,Motion.X,Motion.Y,true);
                Cleared.Remove(UTF8_TO_TCHAR(P.Id.c_str()));
            }
            SmokeCheck(Valid,TEXT("Fixed-clock automatic LOS fixture uses a real nearby hostile separated by authored geometry"));
            EncounterCooldown=0;MovePlayer(.016f);
            SmokeCheck(Screen==EDemoScreen::Explore,TEXT("The real no-input automatic engagement path rejects this occluded nearby hostile"));
            for(const auto& E:Room.Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));
            Time=PreviousClock;EncounterCooldown=100;break;}
        case 8: SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Actual nearby hostile cannot engage through intervening wall bars or blocked furnishing"));break;
        case 9: SetScreen(EDemoScreen::Main);SmokeStage=200;SmokeTime=2.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage>=500&&SmokeStage<600&&SmokeTime>3+(SmokeStage-500)*.25f) {
        const int Index=SmokeStage-500;
        if(Index<4) {
            // Each area is rendered on its own frame. Show the same acquired
            // route state with encounter markers present, then restore it.
            static const TCHAR* Names[]={TEXT("17-map-passage.png"),TEXT("18-map-vigil.png"),TEXT("19-map-armory.png"),TEXT("20-map-gallery.png")};
            if(Index==2)StationRenderReviews.Add(MakeShared<FJsonValueObject>(SmokeStationDrawReview(3,Names[1])));
            Area=Index+1;for(const auto& Entry:WorldRooms()[static_cast<size_t>(Area)].Encounters)Cleared.Remove(UTF8_TO_TCHAR(Entry.Id.c_str()));
            static const FVector2D MapViews[]={FVector2D(26.5,27.5),FVector2D(27,18.5),FVector2D(27.5,11.5),FVector2D(27,20.5)};
            Position=MapViews[Index];Camera=Position;DialogueTime=0;EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
            SmokeCheck(Walkable(Position.X,Position.Y),FString(TEXT("Native room overview is framed from actual walkable ground: "))+Names[Index]);
            Shot(Names[Index]);++SmokeStage;
        }else if(Index<7) {
            // New dressing is reviewed in its actual collision-backed world
            // station. Only the temporary camera/actor fixture is moved; the
            // acquired journey flags are restored before the tour continues.
            if(Index==4)StationTourFlags=Flags;
            static const int Areas[]={2,3,5};
            static const FVector2D Views[]={FVector2D(22.5,11.5),FVector2D(35.5,10.5),FVector2D(14.5,11.5)};
            static const TCHAR* Names[]={TEXT("90-vigil-library-and-altar.png"),TEXT("91-armory-supply-station.png"),TEXT("92-medical-surgical-screen.png")};
            if(Index>4) {
                const int Previous=Index-5;
                StationRenderReviews.Add(MakeShared<FJsonValueObject>(SmokeStationDrawReview(Previous,Names[Previous])));
            }
            const int Station=Index-4;Area=Areas[Station];Position=Views[Station];Camera=Position;
            Flags.Add(TEXT("weapon"));EncounterCooldown=100;DialogueTime=0;ToastTime=0;SetScreen(EDemoScreen::Explore);ScreenTime=2;
            SmokeCheck(Walkable(static_cast<float>(Position.X),static_cast<float>(Position.Y)),
                FString(TEXT("Authored station native camera fixture stands on actual walkable ground: "))+Names[Station]);
            Shot(Names[Station]);++SmokeStage;
        }else if(Index==7) {
            StationRenderReviews.Add(MakeShared<FJsonValueObject>(SmokeStationDrawReview(2,TEXT("92-medical-surgical-screen.png"))));
            ++SmokeStage;
        }else {
            if(!SmokeFurnitureReviewTick(Delta,[&](FKey Key,float Value){NativeProcessedAnalog(Key,Value);}))return;
            Flags=StationTourFlags;
            Cleared=TourCleared;Area=5;Position=FVector2D(4.5,18.5);Camera=Position;SetScreen(EDemoScreen::Explore);SmokeStage=13;SmokeTime=12.9f;
        }
    }
    else if(SmokeStage==2&&SmokeTime>5) {
        NativeClick(TEXT("start"));SmokeCheck(Screen==EDemoScreen::Explore&&Combat.Class==ClassId::Necromancer,TEXT("Creation produces chosen solo class"));SmokeCheck(!Flags.Contains(TEXT("weapon")),TEXT("Player begins vulnerable and unarmed"));
        SmokeCheck(PlayerGait.Distance==0,TEXT("Beginning a character resets the distance-driven gait before any movement"));
        Shot(TEXT("03-cellblock.png"));SmokeStage=3100;
    }
    else if(SmokeStage==3100) {
        // The previous frame captures the genuine starting cell. Test screen
        // direction in the clear main corridor so wall sliding cannot change
        // the intended direction while the key is held across actual ticks.
        Position=MovementStart=FVector2D(27,18.5);Camera=Position;EncounterCooldown=100;
        bool Clear=true;for(float X=-1.2f;X<=1.2f;X+=.2f)for(float Y=-1.2f;Y<=1.2f;Y+=.2f)Clear&=Walkable(static_cast<float>(Position.X)+X,static_cast<float>(Position.Y)+Y);
        SmokeCheck(Clear,TEXT("Native screen-axis movement fixture has clear collision-free ground around its start"));
        MovementGaitStart=PlayerGait.Distance;NativeKey(EKeys::D,false);SmokeStage=3101;SmokeTime=0;
    }
    else if(SmokeStage==3101&&SmokeTime>.25f) {
        const auto From=ProjectWorldPoint(static_cast<float>(MovementStart.X),static_cast<float>(MovementStart.Y));
        const auto To=ProjectWorldPoint(static_cast<float>(Position.X),static_cast<float>(Position.Y));
        SmokeCheck(To.X-From.X>1&&FMath::Abs(To.Y-From.Y)<.5f,TEXT("Native D key moves right on screen with near-zero vertical drift through live engine ticks"));
        SmokeCheck(PlayerGait.Distance>MovementGaitStart&&FMath::Abs((PlayerGait.Distance-MovementGaitStart)-(Position-MovementStart).Size())<.01,
            TEXT("Native screen-right walking advances gait by actual accepted world displacement, independent of elapsed capture time"));
        ReleaseKey(EKeys::D);Position=MovementStart;Camera=Position;NativeAnalog(EKeys::Gamepad_LeftX,1.f);SmokeStage=3102;SmokeTime=0;
    }
    else if(SmokeStage==3102&&SmokeTime>.25f) {
        const auto From=ProjectWorldPoint(static_cast<float>(MovementStart.X),static_cast<float>(MovementStart.Y));
        const auto To=ProjectWorldPoint(static_cast<float>(Position.X),static_cast<float>(Position.Y));
        SmokeCheck(To.X-From.X>1&&FMath::Abs(To.Y-From.Y)<.5f,TEXT("Native left stick held right moves right on screen without vertical drift"));
        NativeAnalog(EKeys::Gamepad_LeftX,0.f);Position=MovementStart;Camera=Position;NativeKey(EKeys::W,false);SmokeStage=3103;SmokeTime=0;
    }
    else if(SmokeStage==3103&&SmokeTime>.25f) {
        const auto From=ProjectWorldPoint(static_cast<float>(MovementStart.X),static_cast<float>(MovementStart.Y));
        const auto To=ProjectWorldPoint(static_cast<float>(Position.X),static_cast<float>(Position.Y));
        SmokeCheck(To.Y-From.Y<-1&&FMath::Abs(To.X-From.X)<.5f,TEXT("Native W key moves up on screen with near-zero horizontal drift"));
        ReleaseKey(EKeys::W);Position=MovementStart;Camera=Position;NativeAnalog(EKeys::Gamepad_LeftX,.1f);SmokeStage=3104;SmokeTime=0;
    }
    else if(SmokeStage==3104&&SmokeTime>.25f) {
        SmokeCheck(Position.Equals(MovementStart,.001)&&!Moving,TEXT("Native sub-deadzone stick input remains stationary before the projection scale conversion"));
        NativeAnalog(EKeys::Gamepad_LeftX,0.f);Moving=false;Position=FVector2D(9.5,9.5);Camera=Position;
        NativeProcessedAnalog(EKeys::Gamepad_LeftX,-1.f);NativeProcessedAnalog(EKeys::Gamepad_LeftY,-.5f);SmokeStage=15;SmokeTime=8;
    }
    else if(SmokeStage==15&&SmokeTime>8.55f) {
        // E deliberately chooses the nearest object. Keep the real key held
        // until the gate is nearer than the cot rather than relying on a fixed
        // interval under different native tick and input-polling rates.
        if(Position.Y<10.5&&SmokeTime<10.f)return;
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION GATE APPROACH: processed=%f,%f position=%s"),GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftY),*Position.ToString());
        const float AxisX=GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftX),AxisY=GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
        SmokeCheck(AxisX<-.9f&&FMath::Abs(AxisX-2*AxisY)<.01f,TEXT("Native gate fixture retains the intended processed world-south stick direction"));
        NativeAnalog(EKeys::Gamepad_LeftX,0.f);NativeAnalog(EKeys::Gamepad_LeftY,0.f);Moving=false;
        SmokeCheck(Position.Y>=10.5&&Walkable(Position.X,Position.Y),TEXT("Native held movement reaches the cell gate through the compact cell's clear south approach"));
        NativeKey(EKeys::E);SmokeCheck(Screen==EDemoScreen::Intro,TEXT("Cell gate interaction starts the dedicated guard scene"));ScreenTime=10.9f;SmokeStage=2000;
    }
    else if(SmokeStage==2000) {
        // The smoke driver runs after the runtime cinematic tick. Give that
        // tick a real frame to catch up its cues after a still-only seek.
        if(CueIndex<2)return;
        SmokeCheck(CueIndex==2&&Dialogue.Contains(TEXT("laugh")),TEXT("Guard-card cinematic still includes its actual laughter cue"));
        Shot(TEXT("04-guard-scene.png"));SmokeStage=4;
    }
    else if(SmokeStage==4&&SmokeTime>9) {
        ScreenTime=21.2f;SmokeStage=2003;
    }
    else if(SmokeStage==2003) {
        if(CueIndex<7)return;
        SmokeCheck(CueIndex==7,TEXT("Still-only cinematic seek catches up all seven due cues before the set-down capture"));
        SmokeCheck(ActorRenderWitnesses.ContainsByPredicate([](const FActorRenderWitness& W){return W.Id==TEXT("intro_Rusk")&&W.Authored&&W.Sheet==TEXT("guard_setdown_bottle_social_atlas");}),
            TEXT("The actual intro draws the complete painted bottle set-down before the empty-handed rise"));
        Shot(TEXT("96-intro-setdown-contact.png"));SmokeStage=2004;
    }
    else if(SmokeStage==2004) {
        ScreenTime=21.4f;SmokeStage=2005;
    }
    else if(SmokeStage==2005) {
        Shot(TEXT("97-intro-setdown-empty-hand.png"));SmokeStage=2006;
    }
    else if(SmokeStage==2006) {
        ScreenTime=21.5f;SmokeStage=2007;
    }
    else if(SmokeStage==2007) {
        Shot(TEXT("98-intro-rise-start.png"));SmokeStage=2008;
    }
    else if(SmokeStage==2008) {
        ScreenTime=26.4f;SmokeStage=2100;
    }
    else if(SmokeStage==2100) {
        SmokeCheck(ActorRenderWitnesses.ContainsByPredicate([](const FActorRenderWitness& W){return W.Id==TEXT("intro_Hobb")&&W.Authored&&W.State==TEXT("Hurt")&&W.Sheet==TEXT("guard_hurt_action_atlas");}),
            TEXT("First struck guard draws his own complete authored Hurt pose at the explicit reaction clock"));
        Shot(TEXT("99-intro-guard-hurt.png"));SmokeStage=2101;
    }
    else if(SmokeStage==2101) {
        ScreenTime=27.1f;SmokeStage=2102;
    }
    else if(SmokeStage==2102) {
        SmokeCheck(ActorRenderWitnesses.ContainsByPredicate([](const FActorRenderWitness& W){return W.Id==TEXT("intro_Hobb")&&W.Authored&&W.State==TEXT("Death")&&W.Sheet==TEXT("guard_death_action_atlas");}),
            TEXT("First struck guard draws the complete authored Death sequence after Hurt finishes"));
        Shot(TEXT("100-intro-guard-death.png"));SmokeStage=2103;
    }
    else if(SmokeStage==2103) {
        ScreenTime=28.3f;SmokeStage=2104;
    }
    else if(SmokeStage==2104) {
        SmokeCheck(ActorRenderWitnesses.ContainsByPredicate([](const FActorRenderWitness& W){return W.Id==TEXT("intro_Hobb")&&W.Authored&&W.State==TEXT("Downed")&&W.Sheet==TEXT("guard_death_action_atlas")&&W.Cell==7;}),
            TEXT("Settled guard holds the genuine final authored Death frame"));
        Shot(TEXT("101-intro-guard-downed.png"));SmokeStage=2105;
    }
    else if(SmokeStage==2105) {
        ScreenTime=29.f;SmokeStage=2001;
    }
    else if(SmokeStage==2001) {
        if(CueIndex<11)return;
        SmokeCheck(CueIndex==11&&Dialogue.Contains(TEXT("Brack")),TEXT("Creature-impact cinematic still includes its actual guard-impact cue"));
        Shot(TEXT("40-opening-creature.png"));SmokeStage=41;
    }
    else if(SmokeStage==41&&SmokeTime>9.4f) {
        ScreenTime=32.5f;SmokeStage=2002;
    }
    else if(SmokeStage==2002) {
        if(CueIndex<13)return;
        SmokeCheck(CueIndex==13&&Dialogue.Contains(TEXT("key")),TEXT("Opening-key cinematic still includes its actual key instruction cue"));
        Shot(TEXT("41-opening-key.png"));SmokeStage=42;
    }
    else if(SmokeStage==42&&SmokeTime>9.8f) {
        AdvanceIntro();
        const FVector2D GateInside=CellGateInside(),GatePoint=GateInside+FVector2D(0,1);
        int DeadGuards=0;for(const Person& P:WorldRooms()[0].People)if((P.Name=="Gaoler Brack"||P.Name=="Gaoler Hobb"||P.Name=="Gaoler Rusk")&&Cleared.Contains(UTF8_TO_TCHAR(P.Id.c_str())))++DeadGuards;
        SmokeCheck(Screen==EDemoScreen::Explore&&Flags.Contains(TEXT("riot"))&&Flags.Contains(TEXT("opening_guards_dead"))&&DeadGuards==3,
            TEXT("Opening creature leaves all three named guards persistently defeated"));
        SmokeCheck(!Flags.Contains(TEXT("cell_open"))&&!Walkable(GatePoint.X,GatePoint.Y)&&!DoorReason().IsEmpty(),
            TEXT("Opening aftermath leaves the starting cell locked for manual key interaction"));
        Position=GateInside;NativeKey(EKeys::E);
        SmokeCheck(Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open"))&&LastSoundTime.Contains(TEXT("key_jingle")),
            TEXT("Native E reaches the fallen gaoler's key through the bars without unlocking the cell"));
        NativeKey(EKeys::F5);Flags.Remove(TEXT("cell_key"));NativeKey(EKeys::F9);
        SmokeCheck(Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open"))&&!Walkable(GatePoint.X,GatePoint.Y),
            TEXT("Native save/load preserves the held key and still-locked cell"));
        NativeKey(EKeys::E);
        SmokeCheck(Flags.Contains(TEXT("cell_open"))&&Walkable(GatePoint.X,GatePoint.Y)&&DoorReason().IsEmpty(),
            TEXT("A second native E uses the key to open the actual gate collision and progression"));
        NativeKey(EKeys::F5);Flags.Remove(TEXT("cell_open"));NativeKey(EKeys::F9);
        SmokeCheck(Flags.Contains(TEXT("cell_open"))&&Flags.Contains(TEXT("cell_key"))&&Flags.Contains(TEXT("opening_guards_dead"))&&Walkable(GatePoint.X,GatePoint.Y),
            TEXT("Native save/load preserves the opened cell and opening-scene outcome"));
        EnterArea(1);
        SmokeCheck(PlayerGait.Distance==0,TEXT("Entering a district resets gait so teleport distance cannot become walking animation"));
        for(const auto& Prop:WorldRooms()[1].Props)if(Prop.Id=="corpse_weapon") {Position=FVector2D(Prop.X,Prop.Y);Key(EKeys::E);break;}
        SmokeCheck(Flags.Contains(TEXT("weapon")),TEXT("Dead-body interaction equips class weapon"));
        for(const auto& E:WorldRooms()[1].Encounters)if(E.Id=="passage_prisoner")Encounter(E);
        int RoundBefore=Combat.Round;Act(ActionId::SoulBolt);SmokeCheck(Combat.Round==RoundBefore+1&&AnimationIndex>=0,TEXT("Runtime action consumes one round and begins animation queue"));
        const int After=Combat.Round;Act(ActionId::Attack);SmokeCheck(Combat.Round==After,TEXT("Input is locked while action animations resolve"));
        AnimationTime=.25f;Shot(TEXT("05-combat.png"));SmokeStage=5;
    }
    else if(SmokeStage==5&&SmokeTime>12) {
        // Exercise actual HUD interaction, encounter, action, outcome and save
        // methods for every class. Animation playback itself is sampled above;
        // these route checks advance its queue synchronously to remain bounded.
        ReducedMotion=true;int TotalTurns=0,LevelUps=0;
        for(int C=0;C<3;++C) {
            SelectedClass=C;BeginCharacter();StartRiot();AdvanceIntro();Position=CellGateInside();NativeKey(EKeys::E);NativeKey(EKeys::E);
            SmokeCheck(Flags.Contains(TEXT("cell_open")),TEXT("Every class can pick up the opening key and unlock its cell"));EnterArea(1);
            for(const auto& P:WorldRooms()[1].Props)if(P.Id=="corpse_weapon") {Position=FVector2D(P.X,P.Y);Interact();}
            int Ups=0;
            for(int A=1;A<6;++A) {
                if(Area!=A)EnterArea(A);
                for(const auto& P:WorldRooms()[static_cast<size_t>(A)].Props)if(P.Id=="service_key"||P.Id=="armory_chest"||P.Id=="armory_lever"||P.Id=="gallery_key") {Position=FVector2D(P.X,P.Y);Interact();}
                for(const auto& Entry:WorldRooms()[static_cast<size_t>(A)].Encounters)if(Entry.Id=="passage_prisoner"||Entry.Id=="vigil_guard"
                    ||Entry.Id=="armory_undead"||Entry.Id=="gallery_brawl"||Entry.Id=="gallery_acolyte"||Entry.Id=="unbound") {
                    Encounter(Entry);int Bound=0;
                    while(!Combat.BattleOver()&&Bound++<50) {
                        Target=Combat.FirstLivingEnemy();Act(ChooseSmokeAction(Combat));
                        for(const auto& Event:Combat.LastAnimations)if(Event.Type==AnimationId::LevelUp)++Ups;
                        AnimationIndex=-1;AnimationTime=0;
                    }
                    TotalTurns+=Combat.Round;
                    SmokeCheck(Combat.Won(),FString::Printf(TEXT("Class %d optional combat tour completes %s"),C,UTF8_TO_TCHAR(Entry.Id.c_str())));
                    if(Combat.Won()) {
                        FinishBattle();
                        if(Entry.Id!="unbound")SmokeCheck(Screen==EDemoScreen::Explore&&ToastTime>0&&Toast.Contains(TEXT("Victory"))&&Toast.Contains(TEXT("XP")),
                            TEXT("Ordinary encounter reward remains visible after returning to exploration"));
                    }
                }
                SmokeCheck(DoorReason().IsEmpty(),FString::Printf(TEXT("Class %d area %d progression unlocks"),C,A));
            }
            SmokeCheck(Combat.Player.Level==3&&Ups==2,TEXT("Exactly two level-ups for class ")+FString::FromInt(C));LevelUps+=Ups;
            Position=FVector2D(4.5,18.5);int HP=Combat.Player.Health;int XP=Combat.Player.XP;int Draughts=Combat.HealingDraughts;
            SmokeCheck(Save(true,TEXT("malediction-smoke-roundtrip.json")),TEXT("Atomic save succeeds"));
            Combat.Player.Health=1;Flags.Empty();
            PlayerGait.Distance=3.25;
            SmokeCheck(Load(TEXT("malediction-smoke-roundtrip.json"))&&Combat.Player.Health==HP&&Combat.Player.XP==XP&&Combat.HealingDraughts==Draughts&&Flags.Contains(TEXT("weapon"))&&Cleared.Contains(TEXT("unbound")),TEXT("Save/load restores class, stats, inventory and world flags"));
            SmokeCheck(PlayerGait.Distance==0,TEXT("Committed save/load resets transient gait while preserving the actual journey"));
        }
        SmokeCheck(LevelUps==6&&TotalTurns>30,TEXT("All class optional combat tours completed with six total level-ups and real battles"));
        AnimationIndex=-1;Area=5;Camera=Position;DialogueTime=0;SetScreen(EDemoScreen::Explore);Shot(TEXT("06-infirmary-cleared.png"));TourCleared=Cleared;SmokeStage=1700;SmokeTime=2.9f;
    }
    else if(SmokeStage>=1700&&SmokeStage<=1702&&SmokeTime>3+(SmokeStage-1700)*.3f) {
        static CombatModel CompletedRoute;
        static TSet<FString> CompletedFlags,CompletedCleared,CompletedNotes;
        static FVector2D CompletedPosition;
        if(SmokeStage==1700) {
            CompletedRoute=Combat;CompletedFlags=Flags;CompletedCleared=Cleared;CompletedNotes=Notes;CompletedPosition=Position;
            const auto& Room=WorldRooms()[1];
            const auto Optional=std::find_if(Room.Encounters.begin(),Room.Encounters.end(),[](const Malediction::Encounter& E){return E.Optional&&!E.PersonId.empty();});
            SmokeCheck(Optional!=Room.Encounters.end(),TEXT("Beyond-level-three progression fixture uses a real optional named hostile"));
            if(Optional!=Room.Encounters.end())for(int C=0;C<3;++C) {
                SelectedClass=C;Combat.SetClass(static_cast<ClassId>(C),TCHAR_TO_UTF8(*CharacterName));Combat.GrantXP(static_cast<int>(XPForLevel(4)-1));
                Flags.Add(TEXT("weapon"));Combat.Unarmed=false;Combat.RestoreAtSanctuary();Cleared.Remove(UTF8_TO_TCHAR(Optional->Id.c_str()));
                Area=1;Position=FVector2D(Optional->X,Optional->Y);Camera=Position;SetScreen(EDemoScreen::Explore);
                const int PreviousMaxHealth=Combat.Player.MaxHealth;Encounter(*Optional);int Turns=0;
                while(!Combat.BattleOver()&&Turns++<50) {Target=Combat.FirstLivingEnemy();Act(ChooseSmokeAction(Combat));AnimationIndex=-1;AnimationTime=0;}
                SmokeCheck(Combat.Won()&&Combat.Player.Level==4&&Combat.Player.MaxHealth>PreviousMaxHealth&&Combat.XPToNextLevel()>0,
                    FString::Printf(TEXT("Class %d earns level four from an actual optional victory and can keep progressing"),C));
                if(Combat.Won())FinishBattle();
                const int EarnedXP=Combat.Player.XP,EarnedHealth=Combat.Player.Health;
                const FString File=FString::Printf(TEXT("malediction-smoke-levels-%d.json"),C);
                const bool Saved=Save(true,File);Combat.SetClass(static_cast<ClassId>(C));
                SmokeCheck(Saved&&Load(File)&&Combat.Player.Level==4&&Combat.Player.XP==EarnedXP&&Combat.Player.Health==EarnedHealth,
                    FString::Printf(TEXT("Class %d level-four XP stats and health survive save/load"),C));
                Combat.GrantXP(static_cast<int>(XPForLevel(7)-Combat.Player.XP));const int HigherMax=Combat.Player.MaxHealth;
                const bool SavedHigher=Save(true,File);Combat.SetClass(static_cast<ClassId>(C));
                SmokeCheck(SavedHigher&&Load(File)&&Combat.Player.Level==7&&Combat.Player.MaxHealth==HigherMax&&Combat.XPToNextLevel()>0,
                    FString::Printf(TEXT("Class %d legitimate level-seven save is accepted without a level-three cap"),C));
                Combat.GrantXP(static_cast<int>(XPForLevel(8)-Combat.Player.XP));
                SmokeCheck(Combat.Player.Level==8&&Combat.XPToNextLevel()>0,FString::Printf(TEXT("Class %d continues gaining levels after a higher-level load"),C));
            }
            ReturnScreen=EDemoScreen::Explore;SetScreen(EDemoScreen::Inventory);
        }else if(SmokeStage==1701)Shot(TEXT("42-higher-level.png"));
        else {
            Combat=CompletedRoute;Checkpoint=Combat;SelectedClass=static_cast<int>(Combat.Class);Flags=CompletedFlags;Cleared=CompletedCleared;Notes=CompletedNotes;
            Area=5;Position=CompletedPosition;Camera=Position;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);
            // A real pre-opening-rework save has riot progress but none of the
            // newer scene/key/gate flags. Exercise normal F9 restoration with
            // that isolated legacy shape, without touching the player's save.
            Flags.Remove(TEXT("opening_guards_dead"));Flags.Remove(TEXT("cell_key"));Flags.Remove(TEXT("cell_open"));
            TArray<FString> StoryGuards;
            for(const Person& P:WorldRooms()[0].People)if(P.Name=="Gaoler Brack"||P.Name=="Gaoler Hobb"||P.Name=="Gaoler Rusk") {
                const FString Id=UTF8_TO_TCHAR(P.Id.c_str());StoryGuards.Add(Id);Cleared.Remove(Id);
            }
            const bool SavedLegacy=Save(true);FString LegacyBytesBefore,LegacyBytesAfter,LegacySource;
            TSharedPtr<FJsonObject> LegacyDocument;
            bool LegacyShape=FFileHelper::LoadFileToString(LegacySource,*SavePath())
                &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(LegacySource),LegacyDocument)&&LegacyDocument.IsValid();
            if(LegacyShape) {
                LegacyDocument->RemoveField(TEXT("appearanceVersion"));LegacyDocument->SetNumberField(TEXT("build"),0);
                LegacyDocument->SetNumberField(TEXT("complexion"),3);LegacyDocument->SetNumberField(TEXT("accent"),3);
                LegacyDocument->SetNumberField(TEXT("head"),2);LegacyDocument->SetNumberField(TEXT("eye"),1);
                FString Bytes;const TSharedRef<TJsonWriter<>> Writer=TJsonWriterFactory<>::Create(&Bytes);
                LegacyShape=FJsonSerializer::Serialize(LegacyDocument.ToSharedRef(),Writer)&&FFileHelper::SaveStringToFile(Bytes,*SavePath());
            }
            const bool ReadLegacy=LegacyShape&&FFileHelper::LoadFileToString(LegacyBytesBefore,*SavePath());
            Combat.Player.Health=1;NativeKey(EKeys::F9);
            SmokeCheck(SavedLegacy&&Screen==EDemoScreen::Explore&&Combat.Class==CompletedRoute.Class
                &&Combat.Player.Name==CompletedRoute.Player.Name&&CharacterName==UTF8_TO_TCHAR(CompletedRoute.Player.Name.c_str())
                &&Combat.Player.Level==CompletedRoute.Player.Level&&Combat.Player.XP==CompletedRoute.Player.XP
                &&Combat.Player.Health==CompletedRoute.Player.Health&&Combat.Player.MaxHealth==CompletedRoute.Player.MaxHealth
                &&Combat.Player.Resource==CompletedRoute.Player.Resource&&Area==5&&Position.Equals(CompletedPosition,.001),
                TEXT("Native F9 restores legacy progressed identity position XP health and resource without resetting the journey"));
            SmokeCheck(Flags.Contains(TEXT("riot"))&&Flags.Contains(TEXT("opening_guards_dead"))&&Flags.Contains(TEXT("cell_key"))&&Flags.Contains(TEXT("cell_open"))
                &&StoryGuards.Num()==3&&std::all_of(StoryGuards.begin(),StoryGuards.end(),[&](const FString& Id){return Cleared.Contains(Id);}),
                TEXT("Legacy riot save normalizes the completed opening key gate and three defeated story guards"));
            SmokeCheck(LegacyShape&&Build==1&&Complexion==2&&Accent==4&&Head==0
                &&Eye==(Combat.Class==ClassId::Vampire?0:Combat.Class==ClassId::Werewolf?2:3),
                TEXT("Legacy appearance migrates to an approved head fixed male body three-tone range gold cloth and fixed class eyes"));
            SmokeCheck(ReadLegacy&&FFileHelper::LoadFileToString(LegacyBytesAfter,*SavePath())&&LegacyBytesAfter==LegacyBytesBefore,
                TEXT("Legacy load migration preserves the original save file bytes"));
            // The smaller starting cell invalidates two positions that were
            // legal in the original cell. Only these old-cell saves relocate;
            // a current legal position must retain its exact ground contact.
            const FVector2D CellPositions[]={FVector2D(8.5,8.5),FVector2D(11.5,9.5),FVector2D(9.5,9.5),FVector2D(9.5,10.5)};
            for(int CellCase=0;CellCase<4;++CellCase) {
                Combat=CompletedRoute;Checkpoint=Combat;SelectedClass=static_cast<int>(Combat.Class);
                CharacterName=UTF8_TO_TCHAR(Combat.Player.Name.c_str());Flags={TEXT("riot"),TEXT("opening_guards_dead")};
                Cleared=CompletedCleared;Notes=CompletedNotes;Area=0;Position=CellPositions[CellCase];Camera=Position;SetScreen(EDemoScreen::Explore);
                const TSet<FString> BeforeFlags=Flags,BeforeCleared=Cleared,BeforeNotes=Notes;
                const int BeforeHead=Head,BeforeTone=Complexion,BeforeCloth=Accent,BeforeFacing=Facing;
                const bool SavedCell=Save(true);FString BeforeCellBytes,AfterCellBytes;
                bool CellShape=SavedCell;
                if(CellCase<2) {
                    FString Source;TSharedPtr<FJsonObject> OldCellDocument;
                    CellShape=FFileHelper::LoadFileToString(Source,*SavePath())
                        &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),OldCellDocument)&&OldCellDocument.IsValid();
                    if(CellShape) {
                        OldCellDocument->RemoveField(TEXT("cellLayoutVersion"));
                        OldCellDocument->RemoveField(TEXT("worldLayoutVersion"));FString OldBytes;
                        CellShape=FJsonSerializer::Serialize(OldCellDocument.ToSharedRef(),TJsonWriterFactory<>::Create(&OldBytes))
                            &&FFileHelper::SaveStringToFile(OldBytes,*SavePath());
                    }
                }
                const bool ReadCell=FFileHelper::LoadFileToString(BeforeCellBytes,*SavePath());
                Combat.Player.Health=1;Flags.Empty();Cleared.Empty();Notes.Empty();NativeKey(EKeys::F9);
                const FVector2D ExpectedCell=CellCase<2?FVector2D(9.5,9.5):CellPositions[CellCase];
                SmokeCheck(CellShape&&Screen==EDemoScreen::Explore&&Area==0&&Position.Equals(ExpectedCell,.001),
                    FString::Printf(TEXT("Native F9 old-cell position fixture %d restores the expected exact legal position"),CellCase));
                SmokeCheck(Combat.Class==CompletedRoute.Class&&Combat.Player.Name==CompletedRoute.Player.Name
                    &&Combat.Player.Level==CompletedRoute.Player.Level&&Combat.Player.XP==CompletedRoute.Player.XP
                    &&Combat.Player.Health==CompletedRoute.Player.Health&&Combat.Player.MaxHealth==CompletedRoute.Player.MaxHealth
                    &&Combat.Player.Resource==CompletedRoute.Player.Resource&&Combat.HealingDraughts==CompletedRoute.HealingDraughts
                    &&Combat.ResourceTonics==CompletedRoute.ResourceTonics&&Head==BeforeHead&&Complexion==BeforeTone&&Accent==BeforeCloth&&Facing==BeforeFacing,
                    FString::Printf(TEXT("Old-cell fixture %d preserves identity progression stats items appearance and facing"),CellCase));
                auto SameSet=[](const TSet<FString>& A,const TSet<FString>& B){return A.Num()==B.Num()&&std::all_of(A.begin(),A.end(),[&](const FString& S){return B.Contains(S);});};
                SmokeCheck(SameSet(Flags,BeforeFlags)&&SameSet(Cleared,BeforeCleared)&&SameSet(Notes,BeforeNotes)
                    &&!Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open")),
                    FString::Printf(TEXT("Old-cell fixture %d preserves partial opening flags cleared actors and notes without unlocking the cell"),CellCase));
                SmokeCheck(ReadCell&&FFileHelper::LoadFileToString(AfterCellBytes,*SavePath())&&AfterCellBytes==BeforeCellBytes,
                    FString::Printf(TEXT("Old-cell fixture %d never rewrites the original save bytes"),CellCase));
            }
            // New-format invalid coordinates and locations that were never
            // legal must remain rejected rather than silently teleporting.
            const FVector2D InvalidCellPositions[]={FVector2D(8.5,8.5),FVector2D(11.9,9.5),FVector2D(.5,.5)};
            for(int InvalidCase=0;InvalidCase<3;++InvalidCase) {
                Combat=CompletedRoute;Flags={TEXT("riot"),TEXT("opening_guards_dead")};Area=0;Position=FVector2D(9.5,9.5);SetScreen(EDemoScreen::Explore);
                bool InvalidShape=Save(true);FString Source;TSharedPtr<FJsonObject> InvalidDocument;
                InvalidShape=InvalidShape&&FFileHelper::LoadFileToString(Source,*SavePath())
                    &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),InvalidDocument)&&InvalidDocument.IsValid();
                if(InvalidShape) {
                    InvalidDocument->SetNumberField(TEXT("x"),InvalidCellPositions[InvalidCase].X);InvalidDocument->SetNumberField(TEXT("y"),InvalidCellPositions[InvalidCase].Y);
                    if(InvalidCase>0)InvalidDocument->RemoveField(TEXT("cellLayoutVersion"));
                    FString Bytes;InvalidShape=FJsonSerializer::Serialize(InvalidDocument.ToSharedRef(),TJsonWriterFactory<>::Create(&Bytes))&&FFileHelper::SaveStringToFile(Bytes,*SavePath());
                }
                const int BeforeHP=Combat.Player.Health,BeforeXP=Combat.Player.XP;
                SmokeCheck(InvalidShape&&!Load()&&Area==0&&Position.Equals(FVector2D(9.5,9.5),.001)
                    &&Combat.Player.Health==BeforeHP&&Combat.Player.XP==BeforeXP,
                    FString::Printf(TEXT("Cell migration rejects current-invalid or never-legal old position fixture %d without changing the journey"),InvalidCase));
            }
            // Only genuinely old, previously walkable station positions may
            // relocate around the newly placed rack, barrel or surgical screen.
            // Current valid positions retain their exact coordinates.
            const FVector2D StationPositions[]={FVector2D(48.5,21.5),FVector2D(50.5,22.5),FVector2D(14.5,8.5),FVector2D(27,20.5),FVector2D(27,20.5)};
            const int StationAreas[]={0,0,5,0,5};
            for(int StationCase=0;StationCase<5;++StationCase) {
                Combat=CompletedRoute;Checkpoint=Combat;SelectedClass=static_cast<int>(Combat.Class);CharacterName=UTF8_TO_TCHAR(Combat.Player.Name.c_str());
                Flags=CompletedFlags;Cleared=CompletedCleared;Notes=CompletedNotes;Area=StationAreas[StationCase];Position=StationPositions[StationCase];Camera=Position;SetScreen(EDemoScreen::Explore);
                const TSet<FString> BeforeFlags=Flags,BeforeCleared=Cleared,BeforeNotes=Notes;
                const int BeforeHead=Head,BeforeTone=Complexion,BeforeCloth=Accent;
                bool StationShape=Save(true);FString Source,BeforeBytes,AfterBytes;TSharedPtr<FJsonObject> Document;
                StationShape=StationShape&&FFileHelper::LoadFileToString(Source,*SavePath())
                    &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Document)&&Document.IsValid();
                if(StationShape&&StationCase<3) {
                    Document->RemoveField(TEXT("stationLayoutVersion"));
                    Document->RemoveField(TEXT("worldLayoutVersion"));FString Bytes;
                    StationShape=FJsonSerializer::Serialize(Document.ToSharedRef(),TJsonWriterFactory<>::Create(&Bytes))&&FFileHelper::SaveStringToFile(Bytes,*SavePath());
                }
                const bool ReadBefore=FFileHelper::LoadFileToString(BeforeBytes,*SavePath());
                Combat.Player.Health=1;Area=1;Position=FVector2D(27,20.5);NativeKey(EKeys::F9);
                const bool CorrectPosition=StationCase<3?(!Position.Equals(StationPositions[StationCase],.001)&&FVector2D::Distance(Position,StationPositions[StationCase])<=2.001)
                    :Position.Equals(StationPositions[StationCase],.001);
                SmokeCheck(StationShape&&Screen==EDemoScreen::Explore&&Area==StationAreas[StationCase]&&CorrectPosition&&Walkable(Position.X,Position.Y),
                    FString::Printf(TEXT("Native F9 station fixture %d restores a nearby reachable floor only for a genuinely old blocked position"),StationCase));
                SmokeCheck(Combat.Class==CompletedRoute.Class&&Combat.Player.Name==CompletedRoute.Player.Name&&Combat.Player.Level==CompletedRoute.Player.Level
                    &&Combat.Player.XP==CompletedRoute.Player.XP&&Combat.Player.Health==CompletedRoute.Player.Health&&Combat.Player.MaxHealth==CompletedRoute.Player.MaxHealth
                    &&Combat.Player.Resource==CompletedRoute.Player.Resource&&Combat.HealingDraughts==CompletedRoute.HealingDraughts&&Combat.ResourceTonics==CompletedRoute.ResourceTonics
                    &&Head==BeforeHead&&Complexion==BeforeTone&&Accent==BeforeCloth,
                    FString::Printf(TEXT("Station migration fixture %d preserves identity progression stats supplies and appearance"),StationCase));
                auto SameSet=[](const TSet<FString>& A,const TSet<FString>& B){return A.Num()==B.Num()&&std::all_of(A.begin(),A.end(),[&](const FString& S){return B.Contains(S);});};
                SmokeCheck(SameSet(Flags,BeforeFlags)&&SameSet(Cleared,BeforeCleared)&&SameSet(Notes,BeforeNotes),
                    FString::Printf(TEXT("Station migration fixture %d preserves all story flags cleared actors and recovered notes"),StationCase));
                SmokeCheck(ReadBefore&&FFileHelper::LoadFileToString(AfterBytes,*SavePath())&&BeforeBytes==AfterBytes,
                    FString::Printf(TEXT("Station migration fixture %d does not rewrite the original save bytes"),StationCase));
            }
            for(int InvalidStation=0;InvalidStation<5;++InvalidStation) {
                Combat=CompletedRoute;Flags=CompletedFlags;Cleared=CompletedCleared;Notes=CompletedNotes;
                Area=InvalidStation==2?5:0;Position=FVector2D(27,20.5);SetScreen(EDemoScreen::Explore);
                bool Shape=Save(true);FString Source;TSharedPtr<FJsonObject> Document;
                Shape=Shape&&FFileHelper::LoadFileToString(Source,*SavePath())
                    &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Document)&&Document.IsValid();
                if(Shape) {
                    const FVector2D Invalid=InvalidStation<3?StationPositions[InvalidStation]:FVector2D(.5,.5);
                    Document->SetNumberField(TEXT("x"),Invalid.X);Document->SetNumberField(TEXT("y"),Invalid.Y);
                    if(InvalidStation==3)Document->RemoveField(TEXT("stationLayoutVersion"));
                    if(InvalidStation==4)Document->SetNumberField(TEXT("stationLayoutVersion"),3);
                    FString Bytes;Shape=FJsonSerializer::Serialize(Document.ToSharedRef(),TJsonWriterFactory<>::Create(&Bytes))&&FFileHelper::SaveStringToFile(Bytes,*SavePath());
                }
                const int BeforeArea=Area,BeforeHP=Combat.Player.Health,BeforeXP=Combat.Player.XP;
                SmokeCheck(Shape&&!Load()&&Area==BeforeArea&&Position.Equals(FVector2D(27,20.5),.001)&&Combat.Player.Health==BeforeHP&&Combat.Player.XP==BeforeXP,
                    FString::Printf(TEXT("Station migration rejects current blocked coordinates arbitrary old walls or unknown version fixture %d without changing the journey"),InvalidStation));
            }
            SmokeWorldSaveCompatibility(CompletedRoute,CompletedFlags,CompletedCleared,CompletedNotes,CompletedPosition,
                [&](FKey Key){NativeKey(Key);});
            // Continue each subsequent visual fixture from the same complete
            // legal route even if this independent compatibility check fails.
            Combat=CompletedRoute;Checkpoint=Combat;SelectedClass=static_cast<int>(Combat.Class);Flags=CompletedFlags;Cleared=CompletedCleared;Notes=CompletedNotes;
            Area=5;Position=CompletedPosition;Camera=Position;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);SmokeStage=500;SmokeTime=2.9f;return;
        }
        ++SmokeStage;
    }
    else if(SmokeStage==13&&SmokeTime>13) {
        // Show the real boss encounter before an attack, then restore the
        // completed route checkpoint so the escape test remains independent.
        Cleared.Remove(TEXT("unbound"));
        for(const auto& Entry:WorldRooms()[5].Encounters)if(Entry.Id=="unbound")Encounter(Entry);
        SmokeCheck(Screen==EDemoScreen::Combat&&!Combat.Enemies.empty()&&Combat.Enemies.front().Kind==EnemyKind::Boss,
            TEXT("Boss UI capture renders an actual live Unbound encounter rather than the cleared room"));
        Shot(TEXT("16-boss.png"));SmokeStage=14;
    }
    else if(SmokeStage==14&&SmokeTime>14) {Combat=Checkpoint;Cleared=TourCleared;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);SmokeStage=6;}
    else if(SmokeStage==6&&SmokeTime>15) {EnterArea(6);SmokeCheck(Screen==EDemoScreen::Ending&&Flags.Contains(TEXT("escaped")),TEXT("Boss defeat permits escape and demo ending"));Shot(TEXT("07-ending.png"));SmokeStage=7;}
    else if(SmokeStage==7&&ScreenTime>8.f) {NativeClick(TEXT("main"));SmokeCheck(Screen==EDemoScreen::Main,TEXT("Ending Main menu control after complete narration"));SmokeStage=8;}
    else if(SmokeStage==8&&SmokeTime>18.5f) {SetScreen(EDemoScreen::Ending);SmokeStage=9;}
    else if(SmokeStage==9&&SmokeTime>19) {NativeClick(TEXT("new"));SmokeCheck(Screen==EDemoScreen::Creation,TEXT("Ending Try another class control"));SmokeStage=10;}
    else if(SmokeStage==10&&SmokeTime>19.5f) {
        if(RecordAudio) {
            // Capture the complete natural guard/card/rum/laughter/shout mix,
            // in addition to the rapid UI and combat fixtures above.
            MusicVolume=.70f;SFXVolume=.72f;VoiceVolume=1.f;UpdateMix();
            Area=0;Flags.Remove(TEXT("riot"));Flags.Remove(TEXT("cell_key"));Flags.Remove(TEXT("cell_open"));Position=CellGateInside();Camera=Position;EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
            NaturalOpeningWallAt=FPlatformTime::Seconds();NativeKey(EKeys::E);NaturalOpeningStartedAt=Time-RecordingStartedAt;SmokeCheck(Screen==EDemoScreen::Intro,TEXT("Recorded natural guard scene starts through the native interaction key"));
            SmokeStage=800;SmokeTime=0;
        }else {SetScreen(EDemoScreen::Main);SmokeStage=600;SmokeTime=2.9f;}
    }
    else if(SmokeStage==800&&SmokeTime>36.5f) {
        SmokeCheck(Screen==EDemoScreen::Explore&&Flags.Contains(TEXT("riot"))&&CueIndex==Cues.Num()-1&&!Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open")),
            TEXT("Recorded guard scene plays every timed cue and reaches the riot naturally"));
        Position=CellGateInside();NaturalKeyWallAt=FPlatformTime::Seconds();NativeKey(EKeys::E);NaturalKeyPickupAt=Time-RecordingStartedAt;
        SmokeCheck(Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open"))&&LastSoundTime.FindRef(TEXT("key_jingle"))>Time-.1f,
            TEXT("Recorded natural aftermath plays the native key-pickup jingle while the cell remains locked"));
        SmokeStage=801;
    }
    else if(SmokeStage==801&&SmokeTime>37.3f) {
        NaturalGateWallAt=FPlatformTime::Seconds();NativeKey(EKeys::E);NaturalGateUnlockedAt=Time-RecordingStartedAt;
        const FVector2D Gate=CellGateInside()+FVector2D(0,1);
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION NATURAL GATE: position=%s key=%d open=%d walkable=%d doorCue=%f now=%f analogX=%f"),*Position.ToString(),Flags.Contains(TEXT("cell_key")),Flags.Contains(TEXT("cell_open")),Walkable(Gate.X,Gate.Y),LastSoundTime.FindRef(TEXT("door_open")),Time,GetOwningPlayerController()->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
        SmokeCheck(Flags.Contains(TEXT("cell_open"))&&Walkable(Gate.X,Gate.Y)&&LastSoundTime.FindRef(TEXT("door_open"))>Time-.1f,
            TEXT("Recorded natural aftermath opens the actual cell gate with its native metal sound"));SmokeStage=802;
    }
    else if(SmokeStage==802&&SmokeTime>38.3f) {
        UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("Malediction-smoke-master"),AudioReviewDir);
        SetScreen(EDemoScreen::Main);SmokeStage=600;SmokeTime=2.9f;
    }
    else if(SmokeStage>=600&&SmokeStage<619&&SmokeTime>3+(SmokeStage-600)*.45f) {
        const int Index=SmokeStage-600;
        if(SmokeAtlasReview>=10&&SmokeAtlasReview<10+WorldActorSheetCount) {
            const FString Sheet=UTF8_TO_TCHAR(WorldActorSheetNames[SmokeAtlasReview-10]);TSet<int> Cells;
            bool Valid=ActorRenderWitnesses.Num()==16&&UntexturedPrimitiveCount==0;
            for(const auto& W:ActorRenderWitnesses) {Valid&=W.Sheet==Sheet&&W.Cell>=0&&W.Cell<16&&W.Textured&&W.Triangles>0;Cells.Add(W.Cell);}
            SmokeCheck(Valid&&Cells.Num()==16,TEXT("All sixteen directional idle and walk frames render through the actual NPC mesh: ")+Sheet);
        }
        if(Index<6) {
            static const TCHAR* Names[]={TEXT("23-poses-vampire.png"),TEXT("24-poses-werewolf.png"),TEXT("25-poses-necromancer.png"),TEXT("26-poses-enemies.png"),TEXT("27-poses-additional-enemies.png"),TEXT("28-poses-props.png")};
            SmokeAtlasReview=Index;Shot(Names[Index]);++SmokeStage;
        }else if(Index==6) {SmokeAtlasReview=6;Shot(TEXT("29-character-scale.png"));++SmokeStage;}
        else if(Index<=9) {
            static const TCHAR* Names[]={TEXT("30-poses-vampire-unarmed.png"),TEXT("31-poses-werewolf-unarmed.png"),TEXT("32-poses-necromancer-unarmed.png")};
            SmokeAtlasReview=Index;Shot(Names[Index-7]);++SmokeStage;
        }
        else if(Index==10) {SmokeAtlasReview=-1;++SmokeStage;}
        else if(Index<18) {
            static const TCHAR* Names[]={TEXT("83-world-guard.png"),TEXT("84-world-rioter.png"),TEXT("85-world-experiment.png"),TEXT("86-world-unbound.png"),TEXT("87-world-acolyte.png"),TEXT("88-world-infected.png"),TEXT("89-world-inmate.png")};
            SmokeAtlasReview=Index-1;Shot(Names[Index-11]);++SmokeStage;
        }
        else {SmokeAtlasReview=-1;SetScreen(EDemoScreen::Main);SmokeStage=11;SmokeTime=20.1f;}
    }
    else if(SmokeStage==11&&SmokeTime>20) {
        if(RecordAudio) {
            TArray<uint8> Bytes;FWaveModInfo Wave;int Peak=0;double Squares=0;int64 Count=0,Clipped=0;
            const bool Valid=FFileHelper::LoadFileToArray(Bytes,*AudioReviewFile)&&Wave.ReadWaveInfo(Bytes.GetData(),Bytes.Num())&&Wave.pBitsPerSample&&*Wave.pBitsPerSample==16;
            if(Valid)for(uint32 I=0;I+1<Wave.SampleDataSize;I+=2) {
                int16 Sample;FMemory::Memcpy(&Sample,Wave.SampleDataStart+I,sizeof(Sample));
                Peak=FMath::Max(Peak,FMath::Abs(static_cast<int>(Sample)));Squares+=static_cast<double>(Sample)*Sample;++Count;if(Sample==MIN_int16||Sample==MAX_int16)++Clipped;
            }
            const double RMS=Count?FMath::Sqrt(Squares/Count)/32768.:0;
            UE_LOG(LogTemp,Display,TEXT("MALEDICTION AUDIO REVIEW: PCM samples=%lld peak=%f rms=%f appVolume=%f unfocusedVolume=%f"),Count,Peak/32768.,RMS,FApp::GetVolumeMultiplier(),FApp::GetUnfocusedVolumeMultiplier());
            SmokeCheck(Valid&&Peak>32&&RMS>.0001,TEXT("Native game master WAV contains audible nonzero PCM output"));
            SmokeCheck(Valid&&Count>0&&Clipped==0,TEXT("Natural guard scene and louder music voice mix contains no clipped native PCM samples"));
            FApp::SetUnfocusedVolumeMultiplier(PreviousUnfocusedVolume);FApp::SetVolumeMultiplier(PreviousAppVolume);
        }
        SmokeCheck(PeakEffects<=3,TEXT("Live rapid-input and battle routes never exceed three simultaneous effect components"));
        for(EDemoScreen Required:{EDemoScreen::Main,EDemoScreen::Creation,EDemoScreen::Explore,EDemoScreen::Combat,EDemoScreen::Pause,EDemoScreen::Inventory,EDemoScreen::Journal,EDemoScreen::Settings,EDemoScreen::Ending,EDemoScreen::Defeat})
            SmokeCheck(VerifiedControlScreens.Contains(static_cast<int>(Required)),FString::Printf(TEXT("Rendered bounds and overlap audit reached player-facing screen %d"),static_cast<int>(Required)));
        NativeClick(TEXT("quit"));SmokeCheck(IsEngineExitRequested(),TEXT("Native Quit control requests orderly process exit"));
        auto Root=MakeShared<FJsonObject>();Root->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Root->SetNumberField(TEXT("checks"),SmokeChecks);Root->SetStringField(TEXT("engine"),TEXT("Unreal Engine 5.8"));Root->SetStringField(TEXT("scope"),TEXT("Slate viewport mouse/key routing, scaled hit tests, menus, direct appearance swatches/name, settings and display changes, exploration and blocked-wall footsteps, pause, equipment, journal, combat controls and every class skill, defeat/retry, atomic save/load, three complete deterministic fighting routes with the first two level-ups, actual optional-victory progression beyond level three and higher-level saves, manual opening key/unlock persistence, thirty-three surviving named hostile F entries, automatic stationary engagement with grace and LOS, independent per-class appearance drafts, explicit per-action Normal/Ranged selection, resident GPU texture/font data, all sprite poses and Quit. Opening creature/guard/key stills seek the cinematic timeline; the optional native master recording plays that scene naturally from start to finish. Deterministic native-event harness, not human playtesting."));
        Root->SetNumberField(TEXT("renderWidth"),RequestedResolution.X);Root->SetNumberField(TEXT("renderHeight"),RequestedResolution.Y);Root->SetNumberField(TEXT("screenshots"),42);
        Root->SetStringField(TEXT("screenshotDirectory"),SmokeScreenshotDirectory());
        TArray<TSharedPtr<FJsonValue>> ExtraScreenshots;ExtraScreenshots.Add(MakeShared<FJsonValueString>(TEXT("43-inventory-keyboard-heal.png")));
        for(const TCHAR* Name:{TEXT("83-world-guard.png"),TEXT("84-world-rioter.png"),TEXT("85-world-experiment.png"),TEXT("86-world-unbound.png"),TEXT("87-world-acolyte.png"),TEXT("88-world-infected.png"),TEXT("89-world-inmate.png")})ExtraScreenshots.Add(MakeShared<FJsonValueString>(Name));
        for(const TCHAR* Name:{TEXT("90-vigil-library-and-altar.png"),TEXT("91-armory-supply-station.png"),TEXT("92-medical-surgical-screen.png")})ExtraScreenshots.Add(MakeShared<FJsonValueString>(Name));
        for(int C=0;C<3;++C)ExtraScreenshots.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%02d-attack-options-class%d.png"),93+C,C)));
        for(const TCHAR* Name:{TEXT("96-intro-setdown-contact.png"),TEXT("97-intro-setdown-empty-hand.png"),TEXT("98-intro-rise-start.png")})ExtraScreenshots.Add(MakeShared<FJsonValueString>(Name));
        for(const TCHAR* Name:{TEXT("99-intro-guard-hurt.png"),TEXT("100-intro-guard-death.png"),TEXT("101-intro-guard-downed.png")})ExtraScreenshots.Add(MakeShared<FJsonValueString>(Name));
        for(int C=0;C<3;++C) {
            for(int Choice=0;Choice<AppearanceHeadCount;++Choice)ExtraScreenshots.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%02d-head-class%d-option%d.png"),44+C*13+Choice,C,Choice)));
            for(int Choice=0;Choice<AppearanceToneCount;++Choice)ExtraScreenshots.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%02d-tone-class%d-option%d.png"),48+C*13+Choice,C,Choice)));
            for(int Choice=0;Choice<AppearanceClothCount;++Choice)ExtraScreenshots.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%02d-cloth-class%d-option%d.png"),51+C*13+Choice,C,Choice)));
        }
        Root->SetArrayField(TEXT("additionalScreenshots"),ExtraScreenshots);
        Root->SetArrayField(TEXT("renderedAppearanceOptions"),AppearanceReviews);
        Root->SetArrayField(TEXT("renderedWorldStations"),StationRenderReviews);
        if(BloodHistoryReview.IsValid())Root->SetObjectField(TEXT("bloodHistoryReview"),BloodHistoryReview);
        Root->SetBoolField(TEXT("offscreen"),FSlateApplication::Get().IsRenderingOffScreen());Root->SetBoolField(TEXT("recordedNativeAudio"),RecordAudio);
        Root->SetArrayField(TEXT("renderedControlLayouts"),ControlLayoutReviews);
        if(RecordAudio) {
            Root->SetStringField(TEXT("nativeMasterAudio"),AudioReviewFile);
            auto Mix=MakeShared<FJsonObject>();Mix->SetNumberField(TEXT("music"),MusicVolume);Mix->SetNumberField(TEXT("sfx"),SFXVolume);Mix->SetNumberField(TEXT("voice"),VoiceVolume);
            Mix->SetStringField(TEXT("scope"),TEXT("Initial recording and complete natural guard scene; UI volume-control fixtures briefly vary these settings earlier in the capture."));Root->SetObjectField(TEXT("nativeRecordingSettings"),Mix);
            auto Opening=MakeShared<FJsonObject>();Opening->SetNumberField(TEXT("sceneStart"),NaturalOpeningStartedAt);Opening->SetNumberField(TEXT("keyPickup"),NaturalKeyPickupAt);Opening->SetNumberField(TEXT("gateUnlocked"),NaturalGateUnlockedAt);Opening->SetStringField(TEXT("units"),TEXT("Seconds from native master-recording start; actual HUD ticks and accepted native E events."));Root->SetObjectField(TEXT("nativeOpeningTimeline"),Opening);
            auto Wall=MakeShared<FJsonObject>();Wall->SetNumberField(TEXT("sceneStart"),NaturalOpeningWallAt-RecordingWallRequestedAt);
            Wall->SetNumberField(TEXT("keyPickup"),NaturalKeyWallAt-RecordingWallRequestedAt);Wall->SetNumberField(TEXT("gateUnlocked"),NaturalGateWallAt-RecordingWallRequestedAt);
            Wall->SetNumberField(TEXT("recordingStartCallDuration"),RecordingWallReturnedAt-RecordingWallRequestedAt);
            Wall->SetStringField(TEXT("units"),TEXT("Monotonic wall seconds from the recording-start request to immediately before the native interaction key; includes screenshot stalls. Audio-thread start and mixer buffers are asynchronous, so this is not a sample-accurate mixer timestamp."));
            Opening->SetObjectField(TEXT("monotonic"),Wall);
            auto Accepted=MakeShared<FJsonObject>();for(const auto& Cue:LastSoundMonotonic)if(Cue.Value>=RecordingWallRequestedAt)Accepted->SetNumberField(Cue.Key.ToString(),Cue.Value-RecordingWallRequestedAt);
            Root->SetObjectField(TEXT("lastAcceptedCueMonotonicTimes"),Accepted);
            Root->SetStringField(TEXT("acceptedCueClock"),TEXT("Monotonic seconds from recording-start request at the accepted Play call after rate limiting; not audio-thread or sample-accurate mixer onset."));
        }
        TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Root->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));FString Path=FPaths::ProjectSavedDir()/TEXT("Logs/Gameplay-smoke.json");IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);FFileHelper::SaveStringToFile(Json,*Path);
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION SMOKE COMPLETE: %d checks, %d failures"),SmokeChecks,SmokeErrors.Num());Smoke=false;
    }
}

void AMaledictionHUD::SmokeWorldSaveCompatibility(const Malediction::CombatModel& CompletedRoute,
    const TSet<FString>& CompletedFlags,const TSet<FString>& CompletedCleared,
    const TSet<FString>& CompletedNotes,const FVector2D& CompletedPosition,
    TFunctionRef<void(FKey)> NativeKey)
{
    // Old-layout documents are validated against the exact prior map
    // before relocation. These tests use the normal native F9 path.
    struct FWorldSaveCase {int Area;double X,Y;int Version;bool Accept,KeepPosition,Locked;};
    const FWorldSaveCase WorldSaveCases[]={
        {0,26.5,28.5,1,true,false,false},{1,27.5,18.5,1,true,false,false},
        {2,25.5,8.5,1,true,false,false},{3,27.5,18.5,1,true,false,false},
        {4,35.5,23.5,1,true,false,false},{5,27.5,5.5,1,true,false,false},
        {0,10.0265078724626,9.43898429974914,1,true,true,true},
        {5,46.925149781755,18.1440124431421,1,true,true,false},
        {1,27.5,18.5,WorldLayoutVersion,false,false,false},
        {1,27.5,18.5,WorldLayoutVersion+1,false,false,false},
        {0,.5,.5,1,false,false,false},
        {0,37.5,11.5,1,false,false,true}
    };
    for(int WorldCase=0;WorldCase<UE_ARRAY_COUNT(WorldSaveCases);++WorldCase) {
        const auto& C=WorldSaveCases[WorldCase];
        Combat=CompletedRoute;Checkpoint=Combat;SelectedClass=static_cast<int>(Combat.Class);
        CharacterName=UTF8_TO_TCHAR(Combat.Player.Name.c_str());Flags=CompletedFlags;Cleared=CompletedCleared;Notes=CompletedNotes;
        Area=5;Position=CompletedPosition;Camera=Position;SetScreen(EDemoScreen::Explore);
        if(C.Locked){Flags.Remove(TEXT("cell_open"));Flags.Remove(TEXT("cell_key"));Flags.Add(TEXT("opening_guards_dead"));}
        const TSet<FString> BeforeFlags=Flags,BeforeCleared=Cleared,BeforeNotes=Notes;
        bool Shape=Save(true);FString Source,BeforeBytes,AfterBytes;TSharedPtr<FJsonObject> Document;
        Shape=Shape&&FFileHelper::LoadFileToString(Source,*SavePath())
            &&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Document)&&Document.IsValid();
        if(Shape) {
            Document->SetNumberField(TEXT("area"),C.Area);Document->SetNumberField(TEXT("x"),C.X);Document->SetNumberField(TEXT("y"),C.Y);
            if(C.Version==1)Document->RemoveField(TEXT("worldLayoutVersion"));
            else Document->SetNumberField(TEXT("worldLayoutVersion"),C.Version);
            FString Bytes;Shape=FJsonSerializer::Serialize(Document.ToSharedRef(),TJsonWriterFactory<>::Create(&Bytes))&&FFileHelper::SaveStringToFile(Bytes,*SavePath());
        }
        const bool ReadBefore=FFileHelper::LoadFileToString(BeforeBytes,*SavePath());
        if(C.Accept)Combat.Player.Health=1;
        NativeKey(EKeys::F9);
        const FVector2D Original(C.X,C.Y);
        const bool PositionOK=C.Accept?(Area==C.Area&&Walkable(Position.X,Position.Y)
            &&(C.KeepPosition?Position.Equals(Original,.000001):!Position.Equals(Original,.001)))
            :(Area==5&&Position.Equals(CompletedPosition,.000001));
        SmokeCheck(Shape&&PositionOK&&Combat.Player.Health==CompletedRoute.Player.Health
            &&Combat.Player.XP==CompletedRoute.Player.XP&&Combat.Player.Level==CompletedRoute.Player.Level
            &&Combat.Player.MaxHealth==CompletedRoute.Player.MaxHealth&&Combat.Player.Resource==CompletedRoute.Player.Resource
            &&Combat.HealingDraughts==CompletedRoute.HealingDraughts&&Combat.ResourceTonics==CompletedRoute.ResourceTonics,
            FString::Printf(TEXT("Native F9 footprint case %d preserves earned statistics and %s"),WorldCase,C.Accept?C.KeepPosition?TEXT("exact legal position"):TEXT("relocates only a valid legacy floor point"):TEXT("rejects invalid or incompatible coordinates")));
        auto SameSet=[](const TSet<FString>& A,const TSet<FString>& B){return A.Num()==B.Num()&&std::all_of(A.begin(),A.end(),[&](const FString& S){return B.Contains(S);});};
        SmokeCheck(SameSet(Flags,BeforeFlags)&&SameSet(Cleared,BeforeCleared)&&SameSet(Notes,BeforeNotes),
            FString::Printf(TEXT("Footprint case %d never invents keys victories or story progress"),WorldCase));
        SmokeCheck(ReadBefore&&FFileHelper::LoadFileToString(AfterBytes,*SavePath())&&BeforeBytes==AfterBytes,
            FString::Printf(TEXT("Footprint case %d never rewrites original journey bytes during load"),WorldCase));
    }
}
