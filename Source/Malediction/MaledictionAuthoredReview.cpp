#include "MaledictionGame.h"
#include "AuthoredAnimation.h"
#include "AppearanceModel.h"
#include "AppearanceFurLayout.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialRenderProxy.h"
#include "MaterialShared.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "UnrealEngine.h"
#include "UnrealClient.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "Slate/SceneViewport.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GameFramework/PlayerInput.h"
#include "WorldActorSpriteLayout.h"
using namespace Malediction;
static bool AuthoredReviewTexturePlaceholder(const UTexture2D* Texture) {
#if WITH_EDITOR
    return Texture&&Texture->IsDefaultTexture();
#else
    return false; // Cooked readiness uses the exact source dimensions and resident RHI.
#endif
}

void AMaledictionHUD::SmokeLocomotionTick()
{
    // Fixtures select a legal viewpoint only. Native viewport axes and normal
    // game ticks drive every start, turn and stop; no animation clock is set.
    struct FCase {FString Id,Actor;int Class=0,Head=0,Room=1,Person=-1,Family=-1;bool Intro=false;};
    static TArray<FCase> Cases;static TArray<TSharedPtr<FJsonValue>> Results,Frames;
    static int Index=-1;static float Started=0,NextCapture=0;static FString Directory;
    UGameViewportClient* Client=GetWorld()->GetGameViewport();FSceneViewport* Viewport=Client?Client->GetGameViewport():nullptr;
    const FInputDeviceId Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto Axis=[&](FKey Key,float Desired){
        float Raw=Desired;FInputAxisProperties Props;const auto* PC=GetOwningPlayerController();
        if(Desired!=0&&PC&&PC->PlayerInput&&PC->PlayerInput->GetAxisProperties(Key,Props)&&Props.Sensitivity>SMALL_NUMBER&&Props.Exponent>SMALL_NUMBER){
            const float Value=(Props.bInvert?-Desired:Desired)/Props.Sensitivity;
            Raw=FMath::Sign(Value)*(Props.DeadZone+(1-Props.DeadZone)*FMath::Pow(FMath::Abs(Value),1/Props.Exponent));
        }
        if(Viewport)Viewport->OnAnalogValueChanged(Viewport->GetCachedGeometry(),FAnalogInputEvent(Key,FModifierKeysState(),Device,false,0,0,FMath::Clamp(Raw,-1.f,1.f)));
    };
    auto Neutral=[&](){Axis(EKeys::Gamepad_LeftX,0);Axis(EKeys::Gamepad_LeftY,0);};
    if(Index<0){
        if(SmokeTime<1)return;
        const TCHAR* Names[]={TEXT("vampire"),TEXT("werewolf"),TEXT("necromancer")};
        for(int C=0;C<3;++C)for(int H=0;H<4;++H){FCase Case;Case.Id=FString::Printf(TEXT("player-%s-head%d-transitions"),Names[C],H);Case.Actor=TEXT("player");Case.Class=C;Case.Head=H;Cases.Add(Case);}
        // One natural patrol per painted family, plus the existing full world
        // suite for all persistent identities. Prefer actual moving routes.
        for(int Family=0;Family<WorldActorSheetCount;++Family){int BestRoom=-1,BestPerson=-1;bool BestPatrol=false;
            // The Unbound is a set-piece encounter, never an ambient Person.
            // Its genuine entering walk and planted rest are driven by the
            // opening timeline; do not invent a patrol solely for this test.
            if(Family==WorldActorSheetIndex(EnemyKind::Boss)){
                FCase Boss;Boss.Id=TEXT("npc-unbound-opening-transitions");Boss.Actor=TEXT("intro_Unbound");Boss.Room=0;Boss.Intro=true;Cases.Add(Boss);continue;
            }
            for(int R=0;R<static_cast<int>(WorldRooms().size());++R)for(int P=0;P<static_cast<int>(WorldRooms()[R].People.size());++P){const auto& Person=WorldRooms()[R].People[P];
                // Match PaintedWorldPose's actual authored civilian predicate.
                // Variant only selects a historical fallback sheet, not an
                // authored identity; a peaceful variant0 is still an inmate.
                const bool Civilian=Person.Kind==EnemyKind::Prisoner&&!HostilePerson(Person);
                if(WorldActorSheetIndex(Person.Kind,Civilian)!=Family)continue;
                const bool Patrol=SampleWorldPerson(WorldRooms()[R],Person,Time,false).Patrolling;
                if(BestPerson<0||(!BestPatrol&&Patrol)){BestRoom=R;BestPerson=P;BestPatrol=Patrol;}
            }
            SmokeCheck(BestPerson>=0,FString::Printf(TEXT("Locomotion painted family %d has a real world identity"),Family));
            if(BestPerson>=0){FCase Case;Case.Id=FString::Printf(TEXT("npc-family%d-natural-transitions"),Family);Case.Room=BestRoom;Case.Person=BestPerson;Case.Family=Family;Case.Actor=UTF8_TO_TCHAR(WorldRooms()[BestRoom].People[BestPerson].Id.c_str());Cases.Add(Case);}
        }
        FCase Intro;Intro.Id=TEXT("opening-island-natural-transitions");Intro.Actor=TEXT("intro_");Intro.Room=0;Intro.Intro=true;Cases.Add(Intro);
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\")))Tag=TEXT("Locomotion-Native");
        Directory=FPaths::ProjectSavedDir()/TEXT("LocomotionReview")/Tag;IFileManager::Get().MakeDirectory(*Directory,true);SmokeBeginCaptureBinding();Index=0;Started=-1;
        SmokeAuthoredBankReview=-1;SmokeAtlasReview=-1;ReducedMotion=false;Brightness=1;Subtitles=true;
    }
    if(Index>=Cases.Num()){
        Neutral();if(SmokePendingCapture.IsValid())return;
        SmokeCheck(Cases.Num()==20,TEXT("Transition review covers twelve player heads, seven NPC families and opening"));
        SmokeCheck(SmokeQueuedCaptures==SmokeCapturedDraws&&SmokeInvalidCaptures==0,TEXT("Every transition PNG is bound to its exact processed native draw"));
        auto Report=MakeShared<FJsonObject>();Report->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Report->SetStringField(TEXT("reviewType"),TEXT("locomotion-transitions"));Report->SetStringField(TEXT("directory"),Directory);
        Report->SetStringField(TEXT("scope"),TEXT("Native viewport start/walk/turn/stop input and natural NPC/intro clocks. Structural flow checks only; source continuity, complete head retention and visual gait quality require the separate audit and inspection."));
        Report->SetNumberField(TEXT("checks"),SmokeChecks);Report->SetNumberField(TEXT("captureMetadataVersion"),1);Report->SetNumberField(TEXT("invalidCaptures"),SmokeInvalidCaptures);Report->SetNumberField(TEXT("queuedCaptures"),SmokeQueuedCaptures);Report->SetNumberField(TEXT("capturedDraws"),SmokeCapturedDraws);
        const FIntPoint Size=Viewport?Viewport->GetSizeXY():FIntPoint::ZeroValue;Report->SetNumberField(TEXT("renderWidth"),Size.X);Report->SetNumberField(TEXT("renderHeight"),Size.Y);Report->SetArrayField(TEXT("cases"),Results);
        TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& E:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(E));Report->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(Directory/TEXT("Locomotion-review.json")));SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
    }
    const auto& Case=Cases[Index];const auto& Room=WorldRooms()[Case.Room];const Person* Person=Case.Person>=0?&Room.People[Case.Person]:nullptr;
    if(Started<0){
        Neutral();SelectedClass=Case.Class;Head=Case.Head;Complexion=0;Accent=0;CharacterName=TEXT("Locomotion verification");BeginCharacter();Area=Case.Room;Flags.Add(TEXT("cell_open"));Flags.Add(TEXT("riot"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;
        Head=Case.Head;Cleared.Empty();Dialogue.Empty();Toast.Empty();DialogueTime=0;ToastTime=0;EncounterCooldown=1000;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);Frames.Empty();
        if(Case.Intro){Flags.Empty();Position=FVector2D(9.5,10.5);Camera=Position;if(Viewport){const FKeyEvent Event(EKeys::E,FModifierKeysState(),Device,false,0,0);Viewport->OnKeyDown(Viewport->GetCachedGeometry(),Event);Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);}SmokeCheck(Screen==EDemoScreen::Intro,TEXT("Opening starts through actual native gate input"));}
        else if(Person){const auto Motion=SampleWorldPerson(Room,*Person,Time,false);Position=FVector2D(27,20.5);Camera=FVector2D(Motion.X,Motion.Y);}
        else {bool Found=false;for(int Y=16;Y<=20&&!Found;++Y)for(int X=12;X<=38&&!Found;++X){bool Clear=true;for(int DY=0;DY<=3&&Clear;++DY)for(int DX=0;DX<=3&&Clear;++DX)Clear=Walkable(X+.5f+DX,Y+.5f+DY);if(Clear){Position=FVector2D(X+.5,Y+.5);Camera=Position;Found=true;}}SmokeCheck(Found,Case.Id+TEXT(": collision-safe four-direction transition lane"));Facing=0;}
        IFileManager::Get().MakeDirectory(*(Directory/Case.Id),true);Started=SmokeTime;NextCapture=SmokeTime+.15f;return;
    }
    const float Elapsed=SmokeTime-Started;FString Stage=TEXT("natural");int RequestedFacing=-1;
    if(Person){Neutral();const auto Motion=SampleWorldPerson(Room,*Person,Time,false);Camera=FVector2D(Motion.X,Motion.Y);Stage=Motion.Speed>.001f?TEXT("walk"):TEXT("stop");RequestedFacing=Motion.Facing;}
    else if(!Case.Intro){
        // Observe a stationary initial pose, four one-second walking legs and
        // a genuine input release after each turn, then a settled final stop.
        static const int Directions[]={1,0,3,2};static const FVector2D Axes[]={FVector2D(-1,-.5),FVector2D(1,-.5),FVector2D(1,.5),FVector2D(-1,.5)};
        const float Active=Elapsed-.45f;const int Leg=FMath::Clamp(FMath::FloorToInt(Active/1.4f),0,3);RequestedFacing=Active<0?0:Directions[Leg];
        if(Active>=0&&Active<5.6f&&FMath::Fmod(Active,1.4f)<1.f){Stage=TEXT("walk");Axis(EKeys::Gamepad_LeftX,Axes[RequestedFacing].X);Axis(EKeys::Gamepad_LeftY,Axes[RequestedFacing].Y);}
        else {Stage=Active<0?TEXT("idle"):TEXT("stop");Neutral();}
    }else Neutral();
    const bool Done=Case.Intro?(Elapsed>38&&Screen!=EDemoScreen::Intro):Elapsed>(Person?12.5f:6.5f);
    // Drain the final processed draw before advancing. Queueing first made
    // Pending true on every tick and wrote the first case forever.
    if(Done){
        Neutral();if(SmokePendingCapture.IsValid())return;
        SmokeCheck(Frames.Num()>=12,Case.Id+TEXT(": native temporal transition samples captured"));auto Result=MakeShared<FJsonObject>();Result->SetStringField(TEXT("id"),Case.Id);Result->SetStringField(TEXT("actor"),Case.Actor);Result->SetNumberField(TEXT("class"),Case.Class);Result->SetNumberField(TEXT("head"),Case.Head);Result->SetBoolField(TEXT("intro"),Case.Intro);Result->SetBoolField(TEXT("npc"),Person!=nullptr||Case.Actor==TEXT("intro_Unbound"));
        if(Person){Result->SetNumberField(TEXT("expectedKind"),static_cast<int>(Person->Kind));Result->SetBoolField(TEXT("expectedCivilian"),Person->Kind==EnemyKind::Prisoner&&!HostilePerson(*Person));Result->SetNumberField(TEXT("expectedFamily"),Case.Family);}
        Result->SetArrayField(TEXT("frames"),Frames);Results.Add(MakeShared<FJsonValueObject>(Result));++Index;Started=-1;return;
    }
    if(SmokeTime>=NextCapture&&!SmokePendingCapture.IsValid()){
        const FString Relative=Case.Id/FString::Printf(TEXT("%04d.png"),Frames.Num());auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("file"),Relative);Frame->SetNumberField(TEXT("time"),Elapsed);Frame->SetStringField(TEXT("captureActor"),Case.Actor);Frame->SetStringField(TEXT("requestedStage"),Stage);Frame->SetNumberField(TEXT("requestedFacing"),RequestedFacing);
        Frame->SetNumberField(TEXT("selectedClass"),SelectedClass);Frame->SetNumberField(TEXT("selectedHead"),Head);Frame->SetNumberField(TEXT("playerGaitDistance"),PlayerGait.Distance);Frame->SetStringField(TEXT("subtitle"),Dialogue);Frame->SetStringField(TEXT("speaker"),Speaker);Frame->SetNumberField(TEXT("cueIndex"),CueIndex);Frame->SetNumberField(TEXT("screenTime"),ScreenTime);
        Frames.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(Directory/Relative,Frame);NextCapture=SmokeTime+(Person||Case.Intro?.25f:.12f);
    }
}

void AMaledictionHUD::SmokeAuthoredTick()
{
    if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionLocomotionReview"))){SmokeLocomotionTick();return;}
    static bool Started=false,Pending=false;
    static unsigned BankIndex=0;
    static int Variant=0,Draws=0,ActualPoses=0;
    static uint64 LastFrame=MAX_uint64;
    static double WaitStarted=0;
    static FString Directory;
    static TArray<TSharedPtr<FJsonValue>> Montages;
    static TSharedPtr<FJsonObject> PendingMontage;
    unsigned Count=0;const AuthoredBank* Banks=AuthoredBanks(Count);
    const bool Options=FParse::Param(FCommandLine::Get(),TEXT("MaledictionAuthoredOptionsReview"));
    const bool Calibration=FParse::Param(FCommandLine::Get(),TEXT("MaledictionAuthoredUntintedReview"));
    SmokeAuthoredUntintedReview=Calibration;
    FString TextureFilter;FParse::Value(FCommandLine::Get(),TEXT("MaledictionAuthoredTexture="),TextureFilter);
    FString TexturePrefix;FParse::Value(FCommandLine::Get(),TEXT("MaledictionAuthoredTexturePrefix="),TexturePrefix);
    auto Included=[&](unsigned I){const FString Name=UTF8_TO_TCHAR(Banks[I].TextureName);return
        (TextureFilter.IsEmpty()||TextureFilter==Name)&&(TexturePrefix.IsEmpty()||Name.StartsWith(TexturePrefix));};
    unsigned SelectedBanks=0;for(unsigned I=0;I<Count;++I)if(Included(I))++SelectedBanks;
    int ChoiceHead=0,ChoiceTone=0,ChoiceCloth=0;
    auto Choose=[&](){
        const int ExplicitHead=BankIndex<Count?Banks[BankIndex].HeadVariant:-1;
        if(ExplicitHead>=0){ChoiceHead=ExplicitHead;ChoiceTone=Variant>=1&&Variant<3?Variant:0;ChoiceCloth=Variant>=3?Variant-2:0;}
        else {ChoiceHead=Variant<4?Variant:0;ChoiceTone=Variant>=4&&Variant<6?Variant-3:0;ChoiceCloth=Variant>=6?Variant-5:0;}
    };Choose();
    auto Finish=[&]() {
        SmokeCheck(SelectedBanks>0,TEXT("Authored pose review selects registered measured banks"));
        SmokeCheck(SmokeQueuedCaptures>0&&SmokeCapturedDraws==SmokeQueuedCaptures&&SmokeInvalidCaptures==0&&!SmokePendingCapture.IsValid(),TEXT("Every authored montage is bound to its exact saved HUD draw"));
        auto Report=MakeShared<FJsonObject>();Report->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Report->SetNumberField(TEXT("checks"),SmokeChecks);
        Report->SetStringField(TEXT("reviewType"),TEXT("authored-poses"));Report->SetStringField(TEXT("scope"),TEXT("Actual discrete painted-frame draws and rigid custom-head joins. Structural and pixel-presence checks require separate human visual inspection."));
        Report->SetStringField(TEXT("directory"),Directory);Report->SetNumberField(TEXT("registeredBanks"),Count);Report->SetNumberField(TEXT("actualPoseDraws"),ActualPoses);
        Report->SetBoolField(TEXT("appearanceOptionsSweep"),Options);
        Report->SetBoolField(TEXT("untintedSourceColourCalibration"),Calibration);
        Report->SetStringField(TEXT("textureFilter"),TextureFilter);Report->SetStringField(TEXT("texturePrefix"),TexturePrefix);Report->SetNumberField(TEXT("selectedBanks"),SelectedBanks);
        Report->SetBoolField(TEXT("offscreen"),FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")));
        UGameViewportClient* V=GetWorld()->GetGameViewport();const FIntPoint Size=V&&V->Viewport?V->Viewport->GetSizeXY():FIntPoint::ZeroValue;
        Report->SetNumberField(TEXT("renderWidth"),Size.X);Report->SetNumberField(TEXT("renderHeight"),Size.Y);Report->SetArrayField(TEXT("montages"),Montages);
        TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& E:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(E));Report->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(FPaths::ProjectSavedDir()/TEXT("Logs/Authored-pose-review.json")));
        SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);
    };
    if(!Started) {
        if(SmokeTime<1)return;
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\")))Tag=TEXT("Native");
        Directory=FPaths::ProjectSavedDir()/TEXT("AuthoredPoseReview")/Tag;IFileManager::Get().MakeDirectory(*Directory,true);
        SmokeBeginCaptureBinding();Started=true;WaitStarted=FPlatformTime::Seconds();
        if(!Count){Finish();return;}
    }
    if(Pending) {
        if(SmokePendingCapture.IsValid())return;
        const auto Capture=PendingMontage->GetObjectField(TEXT("capturedDraw"));
        const auto& DrawsJSON=Capture->GetArrayField(TEXT("authoredPoseDraws"));const auto& Bank=Banks[BankIndex];
        SmokeCheck(DrawsJSON.Num()==static_cast<int>(Bank.Count),TEXT("Authored montage contains every measured frame"));
        for(int I=0;I<DrawsJSON.Num();++I) {
            const auto W=DrawsJSON[I]->AsObject();
            const bool Valid=W->GetBoolField(TEXT("authored"))&&W->GetBoolField(TEXT("authoredZeroDeformation"))&&W->GetBoolField(TEXT("authoredZeroBlend"))
                &&W->GetIntegerField(TEXT("authoredBodyTriangles"))==2*static_cast<int>(AuthoredSourcePatchCount(Bank.Frames[I]))&&W->GetIntegerField(TEXT("authoredFrameIndex"))==I
                &&W->GetStringField(TEXT("authoredTexture"))==UTF8_TO_TCHAR(Bank.TextureName)
                &&W->GetStringField(TEXT("authoredBankName"))==UTF8_TO_TCHAR(AuthoredBankKey(Bank));
            SmokeCheck(Valid,FString::Printf(TEXT("Authored bank %u head %d frame %d submits the exact rigid source patches"),BankIndex,Variant,I));
            const bool Retained=AuthoredRetainsSourceHead(Bank,ChoiceHead);
            SmokeCheck(W->GetIntegerField(TEXT("authoredBankHeadVariant"))==Bank.HeadVariant,TEXT("Actual authored draw identifies the selected complete-body head bank"));
            SmokeCheck(W->GetBoolField(TEXT("authoredRetainedHead"))==Retained&&W->GetIntegerField(TEXT("authoredHeadTriangles"))==(Retained?0:2),TEXT("Authored frame retains drawn default head or draws one rigid custom head"));
            const double DX=W->GetNumberField(TEXT("authoredNeckX"))-W->GetNumberField(TEXT("authoredHeadJointX")),DY=W->GetNumberField(TEXT("authoredNeckY"))-W->GetNumberField(TEXT("authoredHeadJointY"));
            SmokeCheck(FMath::Abs(DX)<.01&&FMath::Abs(DY)<.01,TEXT("Authored rigid custom-head neck is anchored to its measured body joint"));
            if(Bank.Context.Player) {
                const auto Skin=Calibration?Malediction::AppearanceColor{1,1,1}:AppearanceToneColor(Bank.Context.Class,ChoiceTone);
                const auto Cloth=Calibration?Malediction::AppearanceColor{1,1,1}:AppearanceClothColor(Bank.Context.Class,ChoiceCloth);
                const auto& ActualSkin=W->GetArrayField(TEXT("authoredSkinTint"));const auto& ActualCloth=W->GetArrayField(TEXT("authoredClothTint"));
                const float ExpectedSkin[]={Skin.R,Skin.G,Skin.B},ExpectedCloth[]={Cloth.R,Cloth.G,Cloth.B};
                bool Match=W->GetBoolField(TEXT("authoredMaterial"))&&W->GetIntegerField(TEXT("authoredHeadVariant"))==ChoiceHead
                    &&W->GetIntegerField(TEXT("authoredTone"))==ChoiceTone&&W->GetIntegerField(TEXT("authoredCloth"))==ChoiceCloth
                    &&W->GetNumberField(TEXT("authoredCanvasOutputSRGB"))==1&&ActualSkin.Num()==3&&ActualCloth.Num()==3
                    &&W->GetBoolField(TEXT("authoredUntintedCalibration"))==Calibration;
                for(int C=0;C<3&&Match;++C)Match=FMath::Abs(ActualSkin[C]->AsNumber()-ExpectedSkin[C])<.0001&&FMath::Abs(ActualCloth[C]->AsNumber()-ExpectedCloth[C])<.0001;
                SmokeCheck(Match,TEXT("Authored painted body uses the actual MID skin/cloth values and Canvas colour encoding"));
                const bool Canonical=Bank.Context.Class==ClassId::Werewolf&&!Calibration;
                const auto Fur=AppearanceFurTone(ChoiceTone);const float ExpectedFur[]={Fur.Chroma.R,Fur.Chroma.G,Fur.Chroma.B};
                const auto& ActualFur=W->GetArrayField(TEXT("authoredFurChroma"));
                bool FurMatch=W->GetBoolField(TEXT("authoredFurCanonical"))==Canonical&&W->GetBoolField(TEXT("authoredHeadFurCanonical"))==Canonical
                    &&FMath::Abs(W->GetNumberField(TEXT("authoredFurSourceFamilyGain"))-Bank.FurSourceFamilyGain)<.0001
                    &&FMath::Abs(W->GetNumberField(TEXT("authoredFurBrightness"))-Fur.Brightness)<.0001&&ActualFur.Num()==3;
                const float ExpectedHeadGain=Retained?Bank.FurSourceFamilyGain:AppearanceFurSourceFamilyGain(ChoiceHead);
                if(Bank.Context.Class==ClassId::Werewolf)FurMatch&=FMath::Abs(W->GetNumberField(TEXT("authoredHeadFurSourceFamilyGain"))-ExpectedHeadGain)<.0001;
                for(int C=0;C<3&&FurMatch;++C)FurMatch=FMath::Abs(ActualFur[C]->AsNumber()-ExpectedFur[C])<.0001;
                SmokeCheck(FurMatch,TEXT("Actual Werewolf MID maps the selected canonical fur tone across source head families; white calibration disables mapping"));
                const bool ExpectedMask=Bank.FurMaskTexture!=nullptr;
                const FString ExpectedMaskName=ExpectedMask?UTF8_TO_TCHAR(Bank.FurMaskTexture):TEXT("");
                SmokeCheck(W->GetBoolField(TEXT("authoredFurMaskEnabled"))==ExpectedMask
                    &&W->GetStringField(TEXT("authoredFurMaskTexture"))==ExpectedMaskName,
                    TEXT("Actual complete-body MID binds the exact source-sized technical fur mask declared by its measured bank"));
                const bool ExpectedClothMask=Bank.ClothMaskTexture!=nullptr;
                SmokeCheck(W->GetBoolField(TEXT("authoredClothMaskEnabled"))==ExpectedClothMask
                    &&W->GetStringField(TEXT("authoredClothMaskTexture"))==(ExpectedClothMask?UTF8_TO_TCHAR(Bank.ClothMaskTexture):TEXT("")),
                    TEXT("Actual complete-body MID binds its exact source-sized cloth ownership mask"));
                if(!Retained&&Calibration) {
                    const auto& HeadSkin=W->GetArrayField(TEXT("authoredHeadSkinTint"));const auto& HeadCloth=W->GetArrayField(TEXT("authoredHeadClothTint"));
                    bool WhiteHead=W->GetBoolField(TEXT("authoredHeadMaterial"))&&HeadSkin.Num()==3&&HeadCloth.Num()==3;
                    for(int C=0;C<3&&WhiteHead;++C)WhiteHead=FMath::Abs(HeadSkin[C]->AsNumber()-1)<.0001&&FMath::Abs(HeadCloth[C]->AsNumber()-1)<.0001;
                    SmokeCheck(WhiteHead,TEXT("Untinted calibration also uses actual white standalone head MID values"));
                }
            }
            if(Valid)++ActualPoses;
        }
        Montages.Add(MakeShared<FJsonValueObject>(PendingMontage));PendingMontage.Reset();Pending=false;
        if(++Variant>=(Bank.Context.Player?(Calibration?1:Options?(Bank.HeadVariant>=0?8:11):(Bank.HeadVariant>=0?1:AppearanceHeadCount)):1)){Variant=0;++BankIndex;}
        Choose();
        Draws=0;LastFrame=MAX_uint64;WaitStarted=FPlatformTime::Seconds();
    }
    while(BankIndex<Count&&!Included(BankIndex))++BankIndex;
    if(BankIndex>=Count){Finish();return;}
    Choose();
    const auto& Bank=Banks[BankIndex];
    if(!ValidAuthoredBank(Bank)||Bank.Count>16){SmokeCheck(false,TEXT("Authored review requires valid measured banks with at most16 frames per montage"));++BankIndex;return;}
    const bool Changed=SmokeAuthoredBankReview!=static_cast<int>(BankIndex)||SmokeAuthoredHeadReview!=ChoiceHead||Complexion!=ChoiceTone||Accent!=ChoiceCloth;
    SmokeAuthoredBankReview=static_cast<int>(BankIndex);SmokeAuthoredHeadReview=ChoiceHead;SelectedClass=static_cast<int>(Bank.Context.Class);Head=ChoiceHead;Complexion=ChoiceTone;Accent=ChoiceCloth;Time=.5f;
    if(Changed){Draws=0;LastFrame=MAX_uint64;WaitStarted=FPlatformTime::Seconds();return;}
    UTexture2D* BankTexture=Textures.FindRef(FName(UTF8_TO_TCHAR(Bank.TextureName)));
    const bool SourceReady=BankTexture&&!AuthoredReviewTexturePlaceholder(BankTexture)&&BankTexture->GetResource()&&BankTexture->GetResource()->TextureRHI.IsValid()
        &&BankTexture->GetResource()->TextureRHI->GetSizeX()==Bank.TextureWidth&&BankTexture->GetResource()->TextureRHI->GetSizeY()==Bank.TextureHeight;
    // A non-null map can still be awaiting a required Canvas permutation.
    // Count warm frames only after compilation and actual uniform buffers are
    // ready, rather than counting earlier empty submissions as warm-up.
    const int PendingShaderJobs=GShaderCompilingManager?GShaderCompilingManager->GetNumRemainingJobs():0;
    const bool ShaderJobsReady=!GShaderCompilingManager||(!GShaderCompilingManager->IsCompiling()&&!GShaderCompilingManager->HasShaderJobs()&&PendingShaderJobs==0);
    bool Ready=SourceReady&&ShaderJobsReady&&AppearanceMaterial!=nullptr&&AuthoredPoseDrawWitnesses.Num()==static_cast<int>(Bank.Count);
    for(int I=0;I<AuthoredPoseDrawWitnesses.Num();++I){const auto& W=AuthoredPoseDrawWitnesses[I];Ready&=W.Authored&&I<static_cast<int>(Bank.Count)&&W.AuthoredBodyTriangles==2*static_cast<int>(AuthoredSourcePatchCount(Bank.Frames[I]));}
    TArray<const FMaterialRenderProxy*> Proxies;
    for(const auto& Entry:AppearanceMaterials)if(Entry.Value)Proxies.Add(Entry.Value->GetRenderProxy());
    const auto FeatureLevel=GetWorld()->GetFeatureLevel();
    ENQUEUE_RENDER_COMMAND(CheckAuthoredCanvasMaterials)([&Ready,Proxies,FeatureLevel](FRHICommandListImmediate& RHICmdList) {
        for(const auto* Proxy:Proxies) {
            if(!Proxy){Ready=false;continue;}
            Proxy->UpdateUniformExpressionCacheIfNeeded(RHICmdList,FeatureLevel);
            const FMaterial* M=Proxy->GetMaterialNoFallback(FeatureLevel);
            const auto* Map=M?M->GetRenderingThreadShaderMap():nullptr;
            const auto& Cache=Proxy->UniformExpressionCache[FeatureLevel];
            Ready&=Map&&Cache.UniformBuffer.IsValid()&&Cache.CachedUniformExpressionShaderMap==Map;
        }
    });FlushRenderingCommands();
    if(!Ready){Draws=0;LastFrame=LastHUDDrawFrame;}
    else if(LastHUDDrawFrame!=MAX_uint64&&LastHUDDrawFrame!=LastFrame){LastFrame=LastHUDDrawFrame;++Draws;}
    if(!Ready&&FPlatformTime::Seconds()-WaitStarted<20)return;
    if(Ready&&Draws<12)return;
    SmokeCheck(Ready&&Draws>=12,TEXT("Authored montage waits for completed Canvas shaders/uniforms and twelve subsequent rendered frames"));
    const FString Name=Calibration?FString::Printf(TEXT("%02u-%s-untinted-source.png"),BankIndex+1,UTF8_TO_TCHAR(Bank.TextureName))
        :Options?FString::Printf(TEXT("%02u-%s-head%d-tone%d-cloth%d.png"),BankIndex+1,UTF8_TO_TCHAR(Bank.TextureName),ChoiceHead,ChoiceTone,ChoiceCloth)
        :FString::Printf(TEXT("%02u-%s-head%d.png"),BankIndex+1,UTF8_TO_TCHAR(Bank.TextureName),ChoiceHead);
    PendingMontage=MakeShared<FJsonObject>();PendingMontage->SetStringField(TEXT("file"),Name);PendingMontage->SetStringField(TEXT("texture"),UTF8_TO_TCHAR(Bank.TextureName));
    PendingMontage->SetStringField(TEXT("bankName"),UTF8_TO_TCHAR(AuthoredBankKey(Bank)));
    PendingMontage->SetNumberField(TEXT("bank"),BankIndex);PendingMontage->SetNumberField(TEXT("head"),ChoiceHead);PendingMontage->SetNumberField(TEXT("tone"),ChoiceTone);PendingMontage->SetNumberField(TEXT("cloth"),ChoiceCloth);PendingMontage->SetNumberField(TEXT("frames"),Bank.Count);
    PendingMontage->SetNumberField(TEXT("bankHeadVariant"),Bank.HeadVariant);
    PendingMontage->SetBoolField(TEXT("untintedSourceColourCalibration"),Calibration);
    PendingMontage->SetNumberField(TEXT("warmRenderedFrames"),Draws);PendingMontage->SetBoolField(TEXT("canvasMaterialReady"),Ready);
    PendingMontage->SetBoolField(TEXT("sourceNativeRHIReady"),SourceReady);
    PendingMontage->SetBoolField(TEXT("shaderJobsReady"),ShaderJobsReady);PendingMontage->SetNumberField(TEXT("pendingShaderJobs"),PendingShaderJobs);
    PendingMontage->SetNumberField(TEXT("rows"),(Bank.Count+3)/4);PendingMontage->SetNumberField(TEXT("bodyHeight"),FMath::Min(240.f,625.f/((Bank.Count+3)/4)-45.f));
    SmokeQueueCapture(Directory/Name,PendingMontage);Pending=true;
}
