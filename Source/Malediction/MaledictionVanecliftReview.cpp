#include "MaledictionGame.h"
#include "LocalMinimapLayout.h"
#include "AuthoredAnimation.h"
#include "WorldProjection.h"
#include "WorldFurnitureFootprint.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "Slate/SceneViewport.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "UnrealEngine.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"

using namespace Malediction;
void AMaledictionHUD::SmokeVanecliftTick()
{
    static int Stage=0,Index=0,LastBeat=-1,ReactionCase=0,BeforeHP=0,BossHP=0,BossResource=0,BossXP=0;
    static float At=0;
    static float PreviousVolume=1,PreviousUnfocused=1;
    static bool Recording=false;
    static double RecordingStarted=0;
    static TMap<FName,double> AudioObserved;
    static TArray<TSharedPtr<FJsonValue>> AudioEvents;
    static FString Directory;
    static TArray<TSharedPtr<FJsonValue>> Captures;
    static bool Pressed=false;
    static bool WardBeforeCueChecked=false,WardCueChecked=false,WardNarrationChecked=false;
    const bool WorldPurposeOnly=FParse::Param(FCommandLine::Get(),TEXT("MaledictionWorldPurposeOnly"));
    struct FPurposeStep {FVector2D Target;bool Blocked=false;};
    struct FPurposeReview {
        int Route=0,Step=0,Completed=0,BlockedEnds=0,ArrivalViews=0;
        FString Id,PropId;
        FVector2D Start,StepStart,Last,View;
        bool LongX=false,StepStarted=false;
        float LastAdvance=0;
        TArray<FPurposeStep> Steps;
        TArray<TSharedPtr<FJsonValue>> Samples,Routes;
        TSet<FKey> Held;
    };
    static FPurposeReview Purpose;
    static float NormalTimeDilation=1;
    static TSet<int> ThrowRequested[2],ThrowRendered[2];
    static TSet<int> ChainPaintingsRequested,ChainPaintingsRendered;
    static TSet<int> DodgeRequested,DodgeRendered;
    static int DodgeCapturePhase=-1;
    auto ReactionBoss=[](int Case){return Case<7?Case>=5:((Case-7)/6)%2!=0;};
    struct FClashReview {
        int Pair=0,Frame=0,LastContact=-1,Verified=0;
        float PausedClock=0,NextCapture=0;
        bool PauseChecked=false;
        FString Guard,Prisoner,Loser;
        FVector2D View,Corpse;
        TSet<FString> DrawnKeys;
        TSet<int> Contacts;
        TArray<TSharedPtr<FJsonValue>> Summaries;
    };
    static FClashReview Clash;
    auto* Client=GetWorld()->GetGameViewport();auto* Viewport=Client?Client->GetGameViewport():nullptr;
    const auto Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto KeyInput=[&](FKey K) {
        SmokeCheck(Viewport!=nullptr,TEXT("Native scene viewport exists"));if(!Viewport)return;
        const FKeyEvent E(K,FModifierKeysState(),Device,false,0,0);
        Viewport->OnKeyDown(Viewport->GetCachedGeometry(),E);Viewport->OnKeyUp(Viewport->GetCachedGeometry(),E);
    };
    auto ReleasePurposeKeys=[&]() {
        if(Viewport)for(const FKey& Key:Purpose.Held) {
            const FKeyEvent Event(Key,FModifierKeysState(),Device,false,0,0);
            Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);
        }
        Purpose.Held.Reset();
    };
    auto SteerPurposeKeys=[&](const FVector2D& Target) {
        if(!Viewport)return;
        // Digital screen axes become eight oblique world headings under the
        // actual2:1 inverse. Steer real held keys; never assign a moved root.
        const FVector2D Delta=Target-Position;
        const FVector2D Desired=FVector2D(FMath::Clamp(Delta.X,-.18,.18),FMath::Clamp(Delta.Y,-.18,.18)).GetSafeNormal();
        int BestX=0,BestY=0;double Best=-2;
        for(int X=-1;X<=1;++X)for(int Y=-1;Y<=1;++Y)if(X||Y) {
            const auto Raw=ScreenMovementToWorld(static_cast<float>(X),static_cast<float>(Y));
            const double Score=FVector2D::DotProduct(Desired,FVector2D(Raw.X,Raw.Y).GetSafeNormal());
            if(Score>Best){Best=Score;BestX=X;BestY=Y;}
        }
        const FKey Keys[]={EKeys::A,EKeys::D,EKeys::W,EKeys::S};
        const bool Wants[]={BestX<0,BestX>0,BestY<0,BestY>0};
        for(int I=0;I<4;++I)if(Purpose.Held.Contains(Keys[I])!=Wants[I]) {
            const FKeyEvent Event(Keys[I],FModifierKeysState(),Device,false,0,0);
            if(Wants[I]){Viewport->OnKeyDown(Viewport->GetCachedGeometry(),Event);Purpose.Held.Add(Keys[I]);}
            else {Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);Purpose.Held.Remove(Keys[I]);}
        }
    };
    auto ClickControl=[&](const FString& Id) {
        const auto* B=Buttons.FindByPredicate([&](const FDemoButton& V){return V.Id==Id;});
        SmokeCheck(Viewport&&B&&B->Enabled,TEXT("Native clickable control: ")+Id);if(!Viewport||!B||!B->Enabled)return;
        const FIntPoint Size=Viewport->GetSizeXY();const float Scale=FMath::Min(Size.X/1280.f,Size.Y/720.f);
        const FVector2D Pixel((Size.X-1280*Scale)*.5f+(B->Pos.X+B->Size.X*.5f)*Scale,(Size.Y-720*Scale)*.5f+(B->Pos.Y+B->Size.Y*.5f)*Scale);
        const auto& G=Viewport->GetCachedGeometry();const FVector2D Absolute=G.LocalToAbsolute(FVector2D(Pixel.X/Size.X*G.GetLocalSize().X,Pixel.Y/Size.Y*G.GetLocalSize().Y));
        const TSet<FKey> None;TSet<FKey> Down;Down.Add(EKeys::LeftMouseButton);
        Viewport->OnMouseMove(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::Invalid,0,FModifierKeysState()));
        Viewport->OnMouseButtonDown(G,FPointerEvent(Device,0,Absolute,Absolute,Down,EKeys::LeftMouseButton,0,FModifierKeysState()));
        Viewport->OnMouseButtonUp(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
    };
    auto Next=[&](int S){Stage=S;At=SmokeTime;};
    auto Capture=[&](const FString& Id) {
        auto F=MakeShared<FJsonObject>();F->SetStringField(TEXT("id"),Id);F->SetNumberField(TEXT("screen"),static_cast<int>(Screen));
        F->SetNumberField(TEXT("area"),Area);F->SetNumberField(TEXT("facing"),Facing);F->SetNumberField(TEXT("storyChapter"),StoryChapterId);F->SetNumberField(TEXT("storyBeat"),StoryBeatIndex);
        F->SetNumberField(TEXT("playerX"),Position.X);F->SetNumberField(TEXT("playerY"),Position.Y);F->SetNumberField(TEXT("health"),Combat.Player.Health);
        F->SetNumberField(TEXT("animationIndex"),AnimationIndex);F->SetNumberField(TEXT("animationTime"),AnimationTime);
        F->SetStringField(TEXT("caption"),Dialogue);F->SetBoolField(TEXT("riot"),Flags.Contains(TEXT("riot")));F->SetBoolField(TEXT("cellOpen"),Flags.Contains(TEXT("cell_open")));
        if(Stage==3&&StoryBeatIndex==4)F->SetNumberField(TEXT("expectedChainPanel"),StoryPaintingPanel(StoryBeats[4],StoryBeatTime,StoryBeatDuration));
        if(Stage==18&&ReactionCase>=7&&DodgeCapturePhase>=0) {
            F->SetNumberField(TEXT("dodgeCase"),ReactionCase);F->SetNumberField(TEXT("dodgePhase"),DodgeCapturePhase);
            F->SetNumberField(TEXT("dodgeClass"),SelectedClass);F->SetNumberField(TEXT("firstPress"),ReactionFirstPress);
            F->SetBoolField(TEXT("reducedMotion"),ReducedMotion);F->SetStringField(TEXT("captureActor"),TEXT("combat_"));
        }
        if(Stage>=32&&Stage<=38) {F->SetStringField(TEXT("captureActor"),TEXT("npc_riot_gallery_"));F->SetNumberField(TEXT("skirmishPair"),Clash.Pair);F->SetStringField(TEXT("guard"),Clash.Guard);F->SetStringField(TEXT("prisoner"),Clash.Prisoner);}
        else if(Stage>=50&&Stage<=56)F->SetStringField(TEXT("captureActor"),TEXT("player"));
        if((Stage==51&&Index>=8)||(Stage>=53&&Stage<=56)) {
            F->SetBoolField(TEXT("worldPurpose"),true);F->SetNumberField(TEXT("worldLayoutVersion"),WorldLayoutVersion);
            F->SetBoolField(TEXT("arrivalView"),Stage==51);F->SetStringField(TEXT("worldPurposeRoute"),Purpose.Id);
            F->SetNumberField(TEXT("worldPurposeStep"),Purpose.Step);
            F->SetStringField(TEXT("worldPurposePhase"),Stage==51?TEXT("arrival-view"):Stage==53?TEXT("initial-fixture"):TEXT("settled-after-viewport-input"));
            F->SetBoolField(TEXT("movementKeysReleased"),Purpose.Held.IsEmpty());
            if(Stage>=53&&Purpose.Steps.IsValidIndex(Purpose.Step)) {
                const auto& Step=Purpose.Steps[Purpose.Step];F->SetBoolField(TEXT("expectedBlocked"),Stage==55&&Step.Blocked);
                F->SetNumberField(TEXT("requestedTargetX"),Step.Target.X);F->SetNumberField(TEXT("requestedTargetY"),Step.Target.Y);
                F->SetStringField(TEXT("collisionProp"),Purpose.PropId);
            }
            if(Stage==51) {
                TArray<TSharedPtr<FJsonValue>> Props;
                const std::string Prefix=Area==1?"receiving_":Area==4?"gallery_entry_":"medical_entry_";
                for(const auto& Prop:WorldRooms()[static_cast<size_t>(Area)].Props)if(Prop.Id.find(Prefix)==0) {
                    auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),UTF8_TO_TCHAR(Prop.Id.c_str()));
                    Row->SetNumberField(TEXT("worldX"),Prop.X);Row->SetNumberField(TEXT("worldY"),Prop.Y);Row->SetNumberField(TEXT("atlasCell"),Prop.AtlasCell);
                    Props.Add(MakeShared<FJsonValueObject>(Row));
                }
                F->SetArrayField(TEXT("arrivalProps"),Props);
            }
        }
        if(Stage==18&&(ReactionCase==0||ReactionCase==5)&&AnimationIndex>=0) {
            const auto& Event=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
            if(Event.Type==AnimationId::GuardStone||Event.Type==AnimationId::BossStone) {
                const int Family=Event.Type==AnimationId::BossStone?1:0;
                const CombatAnimationContext Context{Combat.Class,Family?EnemyKind::Boss:EnemyKind::Guard,false,false};
                const auto Pose=SampleAuthoredCombat(Event.Type,Context,AnimationTime,false,false);
                SmokeCheck(static_cast<bool>(Pose),TEXT("Actual thrown-stone playback has a complete authored bank"));
                if(Pose) {F->SetNumberField(TEXT("throwFamily"),Family);F->SetNumberField(TEXT("expectedThrowKey"),Pose.Index);F->SetStringField(TEXT("expectedThrowBank"),UTF8_TO_TCHAR(Pose.Bank->TextureName));F->SetStringField(TEXT("captureActor"),TEXT("combat_"));ThrowRequested[Family].Add(static_cast<int>(Pose.Index));}
            }
        }
        SmokeQueueCapture(Directory/(Id+TEXT(".png")),F);Captures.Add(MakeShared<FJsonValueObject>(F));
    };
    if(SmokeTime>1100&&Stage!=99){ReleasePurposeKeys();SmokeCheck(false,TEXT("Vaneclift review completed within1100seconds including full narration"));Next(99);}
    if(Recording)for(const auto& Cue:LastSoundMonotonic)if(Cue.Value>=RecordingStarted&&(!AudioObserved.Contains(Cue.Key)||AudioObserved[Cue.Key]!=Cue.Value)) {
        AudioObserved.Add(Cue.Key,Cue.Value);auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("cue"),Cue.Key.ToString());Row->SetNumberField(TEXT("time"),Cue.Value-RecordingStarted);
        Row->SetNumberField(TEXT("chapter"),StoryChapterId);Row->SetNumberField(TEXT("beat"),StoryBeatIndex);AudioEvents.Add(MakeShared<FJsonValueObject>(Row));
    }
    if(Stage==0) {
        if(SmokeTime<2)return;FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        const bool Safe=!Tag.IsEmpty()&&!Tag.Contains(TEXT(".."))&&!Tag.Contains(TEXT("/"))&&!Tag.Contains(TEXT("\\"))&&!Tag.Contains(TEXT(":"));
        if(!Safe){Smoke=false;FPlatformMisc::RequestExit(false);return;}
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("VanecliftReview")/Tag);FPaths::NormalizeDirectoryName(Directory);
        FString Data=FPaths::ConvertRelativePathToFull(FPlatformMisc::GetEnvironmentVariable(TEXT("MALEDICTION_DATA_DIR")));FPaths::NormalizeDirectoryName(Data);
        if(Data!=Directory/TEXT("Data")||!Data.StartsWith(TEXT("K:/"),ESearchCase::IgnoreCase)){Smoke=false;FPlatformMisc::RequestExit(false);return;}
        IFileManager::Get().MakeDirectory(*Directory,true);SmokeBeginCaptureBinding();Brightness=1;Subtitles=true;ReducedMotion=false;NormalTimeDilation=UGameplayStatics::GetGlobalTimeDilation(this);
        if(WorldPurposeOnly) {
            // Scoped initial fixture only. All traversal after these initial
            // placements uses viewport keys and ordinary MovePlayer ticks.
            SelectedClass=Head=Complexion=Accent=0;Build=1;CharacterName=TEXT("World purpose review");
            Combat=CombatModel(1337);Combat.SetClass(ClassId::Vampire,TCHAR_TO_UTF8(*CharacterName));Combat.Unarmed=true;HasCharacter=true;
            Flags.Empty();Cleared.Empty();Notes.Empty();Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));Flags.Add(TEXT("opening_guards_dead"));Flags.Add(TEXT("story_origin"));
            for(int RoomIndex=1;RoomIndex<=5;++RoomIndex)Flags.Add(FString::Printf(TEXT("story_room_%d"),RoomIndex));
            for(const auto& Person:WorldRooms()[0].People)if(Person.Name=="Gaoler Brack"||Person.Name=="Gaoler Hobb"||Person.Name=="Gaoler Rusk")Cleared.Add(UTF8_TO_TCHAR(Person.Id.c_str()));
            AnimationIndex=-1;Dialogue.Empty();Toast.Empty();DialogueTime=ToastTime=0;EncounterCooldown=1000;
            StopStoryEffects();if(Voice)Voice->Stop();SetScreen(EDemoScreen::Explore);ReleasePurposeKeys();Index=0;Next(50);return;
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionRecordAudio"))) {
            PreviousVolume=FApp::GetVolumeMultiplier();PreviousUnfocused=FApp::GetUnfocusedVolumeMultiplier();
            FApp::SetVolumeMultiplier(1);FApp::SetUnfocusedVolumeMultiplier(1);
            RecordingStarted=FPlatformTime::Seconds();UAudioMixerBlueprintLibrary::StartRecordingOutput(this,1200);Recording=true;
        }
        for(int Chapter=0;Chapter<=7;++Chapter)for(const auto& B:StoryChapter(Chapter)) {
            SmokeCheck(Textures.FindRef(FName(UTF8_TO_TCHAR(B.Texture)))!=nullptr,FString(TEXT("Imported story painting: "))+UTF8_TO_TCHAR(B.Texture));
            USoundWave* Spoken=Sounds.FindRef(FName(UTF8_TO_TCHAR(B.Voice)));
            SmokeCheck(Spoken&&Spoken->Duration>0,FString(TEXT("Imported spoken cue: "))+UTF8_TO_TCHAR(B.Voice));
            if(B.Effect[0])SmokeCheck(Sounds.FindRef(FName(UTF8_TO_TCHAR(B.Effect)))!=nullptr,FString(TEXT("Imported story effect: "))+UTF8_TO_TCHAR(B.Effect));
        }
        Capture(TEXT("00-menu"));Next(1);return;
    }
    if(SmokePendingCapture.IsValid())return;
    // Evaluate the witness attached by the screenshot callback, never a pose
    // retained from the previous tick or an independently reconstructed image.
    while(Clash.Verified<Captures.Num()) {
        const auto Frame=Captures[Clash.Verified++]->AsObject();
        if(Frame->HasField(TEXT("worldPurpose"))) {
            const auto Draw=Frame->GetObjectField(TEXT("capturedDraw"));
            const auto& Actors=Draw->GetArrayField(TEXT("actors"));
            SmokeCheck(Draw->GetBoolField(TEXT("sameRequestedDraw"))&&Draw->GetBoolField(TEXT("screenshotProcessed"))&&Draw->GetBoolField(TEXT("pngExists")),TEXT("World-purpose PNG binds its requested native draw"));
            SmokeCheck(Frame->GetBoolField(TEXT("movementKeysReleased")),TEXT("World-purpose screenshot drains only after all diagnostic movement keys release"));
            SmokeCheck(Actors.Num()==1,TEXT("World-purpose capture contains exactly the actual player draw"));
            if(Actors.Num()==1) {
                const auto Actor=Actors[0]->AsObject();const AuthoredBank* Bank=nullptr;unsigned Count=0;const auto* Banks=AuthoredBanks(Count);
                for(unsigned BankIndex=0;BankIndex<Count;++BankIndex)if(Actor->GetStringField(TEXT("authoredBankName"))==UTF8_TO_TCHAR(AuthoredBankKey(Banks[BankIndex])))Bank=&Banks[BankIndex];
                const int Cell=Actor->GetIntegerField(TEXT("cell"));
                SmokeCheck(Bank&&Cell>=0&&static_cast<unsigned>(Cell)<Bank->Count,TEXT("World-purpose player draw names an exact registered source frame"));
                SmokeCheck(Actor->GetBoolField(TEXT("authored"))&&Actor->GetBoolField(TEXT("authoredRetainedHead"))&&Actor->GetBoolField(TEXT("authoredZeroDeformation"))&&Actor->GetBoolField(TEXT("authoredZeroBlend"))&&Actor->GetIntegerField(TEXT("authoredHeadTriangles"))==0,TEXT("World-purpose player remains a complete attached source body"));
                SmokeCheck(FMath::Abs(Actor->GetNumberField(TEXT("worldX"))-Frame->GetNumberField(TEXT("playerX")))<.001&&FMath::Abs(Actor->GetNumberField(TEXT("worldY"))-Frame->GetNumberField(TEXT("playerY")))<.001,TEXT("Captured actor root is the position reached by the viewport input"));
                if(Bank&&Cell>=0&&static_cast<unsigned>(Cell)<Bank->Count) {
                    const auto& Painted=Bank->Frames[Cell];const auto& Ink=Painted.Sprite.Ink;
                    const float X=static_cast<float>(Actor->GetNumberField(TEXT("screenX"))),Y=static_cast<float>(Actor->GetNumberField(TEXT("screenY"))),Height=static_cast<float>(Actor->GetNumberField(TEXT("authoredHeight")));
                    const bool Mirrored=Actor->GetBoolField(TEXT("authoredMirrored"));
                    const auto A=AuthoredBodyPoint(Painted,static_cast<float>(Ink.Left),static_cast<float>(Ink.Top),X,Y,Height,1,Mirrored);
                    const auto B=AuthoredBodyPoint(Painted,static_cast<float>(Ink.Right),static_cast<float>(Ink.Bottom),X,Y,Height,1,Mirrored);
                    SmokeCheck(FMath::Min(A.X,B.X)>=14&&FMath::Max(A.X,B.X)<=1266&&A.Y>=77&&B.Y<=646,TEXT("Native world-purpose capture contains the entire painted player between HUD edges"));
                    SmokeCheck(Actor->GetIntegerField(TEXT("authoredBodyTriangles"))==2*static_cast<int>(AuthoredSourcePatchCount(Painted)),TEXT("World-purpose body uses exactly its source patches"));
                }
            }
            SmokeCheck(Draw->GetIntegerField(TEXT("texturedVisuals"))>0&&Draw->GetIntegerField(TEXT("untexturedPrimitives"))==0,TEXT("World-purpose frame uses painted textures without placeholder primitives"));
            if(Frame->GetBoolField(TEXT("arrivalView"))) {
                SmokeCheck(Frame->GetArrayField(TEXT("arrivalProps")).Num()==2,TEXT("Each arrival view includes its two explicitly placed functional furnishings"));
                if(Frame->GetIntegerField(TEXT("area"))==5)for(const TCHAR* Required:{TEXT("medical_entry_screen"),TEXT("medical_entry_washstand")}) {
                    TSharedPtr<FJsonObject> Found;
                    for(const auto& Value:Draw->GetArrayField(TEXT("furnitureBounds")))if(Value->AsObject()->GetStringField(TEXT("id"))==Required)Found=Value->AsObject();
                    SmokeCheck(Found.IsValid(),FString(TEXT("Actual medical arrival drawing contains "))+Required);
                    if(Found)SmokeCheck(Found->GetNumberField(TEXT("left"))>=14&&Found->GetNumberField(TEXT("right"))<=1266&&Found->GetNumberField(TEXT("top"))>=77&&Found->GetNumberField(TEXT("bottom"))<=646,TEXT("Actual arrival furniture is fully within the usable viewport"));
                }
                ++Purpose.ArrivalViews;
            }
        }
        if(Frame->HasField(TEXT("expectedChainPanel"))) {
            const auto Draw=Frame->GetObjectField(TEXT("capturedDraw"));
            const int Expected=Frame->GetIntegerField(TEXT("expectedChainPanel"));
            const bool Exact=Draw->GetStringField(TEXT("storyTexture"))==TEXT("story_chains_v1")&&Draw->GetIntegerField(TEXT("storyPanel"))==Expected;
            SmokeCheck(Exact,TEXT("Native painting shows the requested darkness / eyes / chains / corridor panel"));
            if(Exact)ChainPaintingsRendered.Add(Expected);
        }
        if(Frame->HasField(TEXT("throwFamily"))) {
            const auto Draw=Frame->GetObjectField(TEXT("capturedDraw"))->GetObjectField(TEXT("renderWitness"));
            const int Family=Frame->GetIntegerField(TEXT("throwFamily")),Key=Frame->GetIntegerField(TEXT("expectedThrowKey"));
            const bool Exact=Draw->GetBoolField(TEXT("authored"))&&Draw->GetBoolField(TEXT("authoredZeroDeformation"))&&Draw->GetBoolField(TEXT("authoredZeroBlend"))
                &&Draw->GetStringField(TEXT("authoredTexture"))==Frame->GetStringField(TEXT("expectedThrowBank"))&&Draw->GetIntegerField(TEXT("authoredFrameIndex"))==Key;
            SmokeCheck(Exact,TEXT("Throw temporal PNG contains the actual intended complete body key without morphing"));
            if(Exact)ThrowRendered[Family].Add(Key);
        }
        if(Frame->HasField(TEXT("dodgePhase"))) {
            const auto Draw=Frame->GetObjectField(TEXT("capturedDraw"))->GetObjectField(TEXT("renderWitness"));
            const auto D=Draw->GetObjectField(TEXT("concurrentDodge"));
            const int Phase=Frame->GetIntegerField(TEXT("dodgePhase")),Class=Frame->GetIntegerField(TEXT("dodgeClass"));
            const FString ClassName=Class==0?TEXT("vampire"):Class==1?TEXT("werewolf"):TEXT("necromancer");
            const bool Identity=D->GetBoolField(TEXT("drawn"))&&D->GetBoolField(TEXT("measured"))&&D->GetBoolField(TEXT("zeroDeformation"))
                &&D->GetBoolField(TEXT("retainedHead"))&&D->GetIntegerField(TEXT("head"))==0&&D->GetIntegerField(TEXT("headTriangles"))==0
                &&D->GetStringField(TEXT("bank")).Contains(ClassName)&&D->GetStringField(TEXT("bank")).Contains(TEXT("unarmed"));
            SmokeCheck(Identity,TEXT("Concurrent Dodge PNG shows the exact attached default head and unarmed body without morphing"));
            SmokeCheck(Draw->GetIntegerField(TEXT("actor"))>=0&&Draw->GetStringField(TEXT("type")).Contains(TEXT("stone")),TEXT("Enemy projectile action remains active while the player ducks"));
            SmokeCheck(FMath::Abs(D->GetNumberField(TEXT("footY"))-479)<.02&&D->GetNumberField(TEXT("bodyTriangles"))>=2,TEXT("Concurrent Dodge keeps the painted body on the combat floor"));
            if(Phase==0) {
                SmokeCheck(D->GetBoolField(TEXT("clear"))&&!D->GetBoolField(TEXT("recovering"))&&D->GetNumberField(TEXT("flight"))>=.99,
                    TEXT("Measured clear drawing is already present at first projectile contact"));
                SmokeCheck(D->GetNumberField(TEXT("paintedTop"))-(D->GetNumberField(TEXT("projectileY"))+D->GetNumberField(TEXT("projectileRadiusY")))>=2,
                    TEXT("Full projectile bitmap bottom clears the alpha-measured whole duck silhouette"));
            } else {
                SmokeCheck(D->GetBoolField(TEXT("recovering"))&&D->GetNumberField(TEXT("projectileX"))+D->GetNumberField(TEXT("projectileRadiusX"))<D->GetNumberField(TEXT("farLeft")),
                    TEXT("Recovery begins only after the entire projectile passes the complete owned body bounds"));
                if(Phase==2)SmokeCheck(D->GetNumberField(TEXT("progress"))>.83,TEXT("Full authored late recovery remains visible"));
            }
            if(Identity)DodgeRendered.Add(Phase);
        }
        if(!Frame->HasField(TEXT("skirmishPair")))continue;
        const auto Draw=Frame->GetObjectField(TEXT("capturedDraw"));
        struct FPairedDraw {TSharedPtr<FJsonObject> Actor,State;AuthoredSelection Pose;};FPairedDraw Pair[2];
        const FString Ids[]={Frame->GetStringField(TEXT("guard")),Frame->GetStringField(TEXT("prisoner"))};
        for(int I=0;I<2;++I) {
            for(const auto& Value:Draw->GetArrayField(TEXT("actors")))if(Value->AsObject()->GetStringField(TEXT("id"))==Ids[I])Pair[I].Actor=Value->AsObject();
            for(const auto& Value:Draw->GetArrayField(TEXT("skirmishes")))if(Value->AsObject()->GetStringField(TEXT("id"))==Ids[I])Pair[I].State=Value->AsObject();
            SmokeCheck(Pair[I].Actor.IsValid()&&Pair[I].State.IsValid(),TEXT("Exact skirmish PNG contains both persistent actor identities"));
            if(!Pair[I].Actor.IsValid()||!Pair[I].State.IsValid())continue;
            const auto W=Pair[I].Actor,Saved=Pair[I].State;
            const bool Dead=Saved->GetBoolField(TEXT("defeated")),Hurt=Saved->GetBoolField(TEXT("reacting")),Attack=Saved->GetBoolField(TEXT("attacking")),Walk=Saved->GetBoolField(TEXT("walking"));
            const FString Expected=Dead?TEXT("SkirmishDeath"):Hurt?TEXT("SkirmishHurt"):Attack?TEXT("SkirmishAttack"):Walk?TEXT("SkirmishWalk"):TEXT("SkirmishIdle");
            const CombatAnimationContext Context{Combat.Class,static_cast<EnemyKind>(W->GetIntegerField(TEXT("kind"))),false,false};
            const int FacingSaved=Saved->GetIntegerField(TEXT("facing"));bool Mirror=false;
            if(Dead||Hurt||Attack) {
                const AnimationId Action=Dead?AnimationId::Death:static_cast<AnimationId>(Saved->GetIntegerField(Hurt?TEXT("reaction"):TEXT("attack")));
                Pair[I].Pose=SampleAuthoredCombat(Action,Context,static_cast<float>(Saved->GetNumberField(Dead||Hurt?TEXT("reactionElapsed"):TEXT("attackElapsed"))),false,false);
                if(Pair[I].Pose)Mirror=AuthoredCombatMirrored(*Pair[I].Pose.Bank)!=(FacingSaved==1||FacingSaved==2);
            } else {
                const auto Selected=SampleAuthoredLocomotion(Context,static_cast<AuthoredDirection>(FacingSaved),Walk,0,Saved->GetNumberField(TEXT("distance")));
                Pair[I].Pose=Selected.Pose;Mirror=Selected.Mirrored;
            }
            const bool Authored=W->GetBoolField(TEXT("authored"));
            SmokeCheck(Authored&&W->GetBoolField(TEXT("textured"))&&W->GetBoolField(TEXT("visible"))&&W->GetStringField(TEXT("state"))==Expected,TEXT("Actual paired actor visibly renders the required authored state"));
            if(Authored&&Pair[I].Pose) {
                SmokeCheck(W->GetBoolField(TEXT("authoredZeroDeformation"))&&W->GetBoolField(TEXT("authoredZeroBlend"))&&W->GetBoolField(TEXT("authoredRetainedHead"))&&W->GetIntegerField(TEXT("authoredHeadTriangles"))==0,TEXT("Actual skirmish body retains attached identity without morphing or detached heads"));
                SmokeCheck(W->GetStringField(TEXT("sheet"))==UTF8_TO_TCHAR(Pair[I].Pose.Bank->TextureName)&&W->GetIntegerField(TEXT("cell"))==static_cast<int>(Pair[I].Pose.Index)&&W->GetBoolField(TEXT("authoredMirrored"))==Mirror,TEXT("Exact drawn attack/locomotion key matches the shared saved pair clock"));
            } else SmokeCheck(false,TEXT("Skirmish action has an available authored bank, never invisible or rig fallback"));
            const float X=static_cast<float>(Saved->GetNumberField(TEXT("worldX"))),Y=static_cast<float>(Saved->GetNumberField(TEXT("worldY")));
            const auto Foot=ProjectWorldPoint(X,Y,static_cast<float>(Draw->GetNumberField(TEXT("cameraX"))),static_cast<float>(Draw->GetNumberField(TEXT("cameraY"))));
            SmokeCheck(FMath::Abs(W->GetNumberField(TEXT("worldX"))-X)<.001&&FMath::Abs(W->GetNumberField(TEXT("worldY"))-Y)<.001&&WorldActorPositionSafe(WorldRooms()[4],X,Y),TEXT("Drawn skirmish root matches actual collision-safe world position"));
            SmokeCheck(FMath::Abs(W->GetNumberField(TEXT("screenX"))-Foot.X)<.02&&FMath::Abs(W->GetNumberField(TEXT("screenY"))-Foot.Y-4.f*64.f/44.f)<.02,TEXT("Complete body foot remains anchored to the projected floor through attack/hurt/death"));
            Clash.DrawnKeys.Add(Ids[I]+TEXT("|")+Expected+TEXT("|")+FString::FromInt(W->GetIntegerField(TEXT("cell"))));
        }
        if(Pair[0].State.IsValid()&&Pair[1].State.IsValid()) {
            const int Contact=Pair[0].State->GetIntegerField(TEXT("contact"));
            SmokeCheck(Contact==Pair[1].State->GetIntegerField(TEXT("contact")),TEXT("Both rendered combatants share one contact event index"));
            if(Contact>=0&&!Clash.Contacts.Contains(Contact)) {
                const int A=Contact%2,V=1-A;
                if(Pair[A].Actor.IsValid()&&Pair[V].Actor.IsValid()&&Pair[A].Pose&&Pair[V].Pose&&Pair[A].State->GetBoolField(TEXT("attacking"))) {
                    SmokeCheck(Pair[V].State->GetBoolField(TEXT("reacting"))||Pair[V].State->GetBoolField(TEXT("defeated")),TEXT("Captured painted contact coincides with opponent hurt/death"));
                    const auto Attack=Pair[A].Actor,Victim=Pair[V].Actor;const auto& Source=*Pair[A].Pose.Frame;
                    SmokeCheck(Source.HasWeaponContact,TEXT("Captured impact key contains a measured painted weapon contact"));
                    if(Source.HasWeaponContact) {
                        const auto Hit=AuthoredBodyPoint(Source,Source.WeaponContact.X,Source.WeaponContact.Y,static_cast<float>(Attack->GetNumberField(TEXT("screenX"))),static_cast<float>(Attack->GetNumberField(TEXT("screenY"))),static_cast<float>(Attack->GetNumberField(TEXT("authoredHeight"))),1,Attack->GetBoolField(TEXT("authoredMirrored")));
                        const auto& TargetPaintFrame=*Pair[V].Pose.Frame;const auto& Ink=TargetPaintFrame.Sprite.Ink;
                        const float VX=static_cast<float>(Victim->GetNumberField(TEXT("screenX"))),VY=static_cast<float>(Victim->GetNumberField(TEXT("screenY"))),H=static_cast<float>(Victim->GetNumberField(TEXT("authoredHeight")));
                        const auto L=AuthoredBodyPoint(TargetPaintFrame,static_cast<float>(Ink.Left),static_cast<float>(Ink.Top),VX,VY,H,1,Victim->GetBoolField(TEXT("authoredMirrored"))),R=AuthoredBodyPoint(TargetPaintFrame,static_cast<float>(Ink.Right),static_cast<float>(Ink.Bottom),VX,VY,H,1,Victim->GetBoolField(TEXT("authoredMirrored")));
                        const float DX=FMath::Max(0.f,FMath::Max(FMath::Min(L.X,R.X)-Hit.X,Hit.X-FMath::Max(L.X,R.X))),DY=FMath::Max(0.f,FMath::Max(FMath::Min(L.Y,R.Y)-Hit.Y,Hit.Y-FMath::Max(L.Y,R.Y)));
                        const float Gap=FMath::Sqrt(DX*DX+DY*DY);Frame->SetNumberField(TEXT("paintedContactBodyGap"),Gap);
                        SmokeCheck(Gap<=H*.12f,TEXT("Rendered physical weapon reaches opposing painted body bounds within small contact tolerance"));
                    }
                    Clash.Contacts.Add(Contact);
                }
            }
        }
    }
    if(Stage==1&&SmokeTime-At>.3f){ClickControl(TEXT("new"));Next(2);return;}
    if(Stage==2&&SmokeTime-At>.4f){SmokeCheck(Screen==EDemoScreen::Creation,TEXT("NewGame mouse reaches creator"));Capture(TEXT("01-creator"));Next(21);return;}
    if(Stage==21&&SmokeTime-At>.3f){ClickControl(TEXT("start"));SmokeCheck(Screen==EDemoScreen::Intro&&StoryChapterId==0,TEXT("Creator enters origin chapter"));LastBeat=-1;Next(3);return;}
    if(Stage==3) {
        if(Screen==EDemoScreen::Intro&&StoryBeatIndex==3&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio"))) {
            if(!WardBeforeCueChecked&&StoryBeatTime>.1f&&StoryBeatTime<.3f) {
                SmokeCheck(!StoryEffectStarted&&!IsValid(StoryEffect)&&!StoryVoiceStarted,TEXT("Ward distress and narration wait for their separate authored leads"));WardBeforeCueChecked=true;
            }
            if(!WardCueChecked&&StoryBeatTime>.8f&&StoryBeatTime<3.7f) {
                SmokeCheck(WardBeforeCueChecked&&StoryEffectStarted&&IsValid(StoryEffect)&&StoryEffect->IsPlaying(),TEXT("Recorded distress actually plays before the ward narration"));
                SmokeCheck(!StoryVoiceStarted&&(!Voice||!Voice->IsPlaying()),TEXT("Ward narration leaves the entire recorded cry audible on its own"));
                WardCueChecked=true;Capture(TEXT("02-ward-recorded-distress"));return;
            }
            if(!WardNarrationChecked&&StoryBeatTime>4.7f) {
                SmokeCheck(WardCueChecked&&StoryVoiceStarted&&Voice&&Voice->IsPlaying(),TEXT("Ward narration starts after the complete recorded cry"));
                SmokeCheck(!IsValid(StoryEffect)||!StoryEffect->IsPlaying(),TEXT("Recorded distress has finished before the delayed narrator speaks"));
                WardNarrationChecked=true;Capture(TEXT("02-ward-narration-after-distress"));return;
            }
        }
        if(Screen==EDemoScreen::Intro&&StoryBeatTime>.25f&&LastBeat!=StoryBeatIndex){LastBeat=StoryBeatIndex;SmokeCheck(ActorRenderWitnesses.IsEmpty(),TEXT("Story has no world actor cast"));Capture(FString::Printf(TEXT("02-origin-%02d"),StoryBeatIndex));return;}
        if(Screen==EDemoScreen::Intro&&StoryBeatIndex==4) {
            const int Painting=StoryPaintingPanel(StoryBeats[4],StoryBeatTime,StoryBeatDuration);
            if(!ChainPaintingsRequested.Contains(Painting)) {ChainPaintingsRequested.Add(Painting);Capture(FString::Printf(TEXT("02-chains-panel-%d"),Painting));return;}
        }
        if(Screen==EDemoScreen::Intro&&StoryBeatIndex!=4&&StoryBeatTime>.65f&&!FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio"))){KeyInput(EKeys::Enter);return;}
        if(Screen!=EDemoScreen::Intro) {
            SmokeCheck(!IsValid(StoryEffect),TEXT("Leaving a chapter releases its owned effect after playback or skip"));
            if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio")))SmokeCheck(WardCueChecked&&WardNarrationChecked,TEXT("Full origin includes the recorded experiment memory followed by its narration"));
            SmokeCheck(LastBeat==10&&Flags.Contains(TEXT("riot"))&&!Flags.Contains(TEXT("cell_open"))&&!Flags.Contains(TEXT("weapon")),TEXT("Origin/cards/breach completes into unarmed locked cell"));
            SmokeCheck(ChainPaintingsRendered.Num()==4,TEXT("All four dark awakening paintings were captured from the actual native timeline"));
            Index=0;Next(4);return;
        }
    }
    if(Stage==4&&SmokeTime-At>.35f) {
        Facing=Index;Camera=Position;Next(41);return;
    }
    if(Stage==41&&SmokeTime-At>.2f){Capture(FString::Printf(TEXT("03-local-map-facing-%d"),Index));++Index;Next(Index>=4?5:4);return;}
    if(Stage==5&&SmokeTime-At>.35f) {
        for(int Y=0;Y<36;++Y)for(int X=0;X<54;++X)if(IsOpeningCellDoorway(X,Y))SmokeCheck(!Walkable(X+.5f,Y+.5f),TEXT("Occupied cell remains physically barred after riot"));
        Position=FVector2D(9.5,10.5);Camera=Position;KeyInput(EKeys::E);
        SmokeCheck(Flags.Contains(TEXT("cell_key"))&&!Flags.Contains(TEXT("cell_open")),TEXT("First interaction takes key without opening lock"));Next(6);return;
    }
    if(Stage==6&&SmokeTime-At>.3f){KeyInput(EKeys::E);SmokeCheck(Flags.Contains(TEXT("cell_open")),TEXT("Second interaction unlocks player's cell only"));Capture(TEXT("04-own-cell-open"));Index=1;Next(7);return;}
    if(Stage==7&&SmokeTime-At>.3f){EnterArea(Index);SmokeCheck(Screen==EDemoScreen::Intro&&StoryChapterId==Index,TEXT("First room entry starts its unique picture chapter"));Next(8);return;}
    if(Stage==8&&SmokeTime-At>.4f){Capture(FString::Printf(TEXT("05-room-chapter-%d"),Index));Next(9);return;}
    if(Stage==9&&SmokeTime-At>.3f){
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio"))&&Screen==EDemoScreen::Intro)return;
        if(Screen==EDemoScreen::Intro)KeyInput(EKeys::Escape);
        SmokeCheck(Screen==EDemoScreen::Explore&&Flags.Contains(FString::Printf(TEXT("story_room_%d"),Index)),TEXT("Chapter completes only that room's visit state"));EncounterCooldown=100;Next(10);return;
    }
    if(Stage==10&&SmokeTime-At>.3f){Capture(FString::Printf(TEXT("06-room-world-%d"),Index));if(++Index<=5)Next(7);else Next(11);return;}
    if(Stage==11&&SmokeTime-At>.3f) {
        SelectedClass=0;Combat=CombatModel(17);Combat.SetClass(ClassId::Vampire,"Vaneclift test");Combat.GrantXP(500);Flags.Add(TEXT("weapon"));Flags.Add(TEXT("armory_chest"));
        Area=1;Encounter(Malediction::Encounter{"vaneclift_fixture","D20 input fixture",4.5f,18.5f,{EnemyKind::Guard},true});Combat.Enemies[0].Health=Combat.Enemies[0].MaxHealth=1000;
        EnemyDisplayHP[0]=1000;DialogueTime=ToastTime=0;Next(12);return;
    }
    if(Stage==12&&SmokeTime-At>.35f){ClickControl(TEXT("attack"));Next(13);return;}
    if(Stage==13&&SmokeTime-At>.35f){Capture(TEXT("07-d20-attack-choices"));Next(131);return;}
    if(Stage==131&&SmokeTime-At>.2f){KeyInput(EKeys::Three);SmokeCheck(Combat.Round==1&&AnimationIndex>=0,TEXT("Native critical input consumes exactly one turn"));bool Critical=false;for(const auto& E:Combat.LastAnimations)if(E.Check.Rolled)Critical=E.Check.Intent==AttackIntent::CriticalAttempt&&E.Check.DC==14;SmokeCheck(Critical,TEXT("Actual action contains critical-intent d20 outcome"));Next(14);return;}
    if(Stage==14&&SmokeTime-At>.3f){Capture(TEXT("08-d20-resolved"));Next(15);return;}
    if(Stage==15&&AnimationIndex<0){ReactionCase=0;Next(16);return;}
    if(Stage==16&&SmokeTime-At>.3f) {
        const bool Boss=ReactionBoss(ReactionCase);
        SelectedClass=ReactionCase<7?1:(ReactionCase-7)%3;Head=0;Complexion=Accent=0;
        ReducedMotion=ReactionCase>=7&&((ReactionCase-7)/3)%2!=0;
        Combat=CombatModel(29);Combat.SetClass(static_cast<ClassId>(SelectedClass),"Reaction test");Area=Boss?5:1;
        Flags.Remove(TEXT("weapon"));Flags.Remove(TEXT("ranged"));
        Encounter(Malediction::Encounter{"reaction_fixture","Projectile reaction fixture",4.5f,18.5f,{Boss?EnemyKind::Boss:EnemyKind::Guard},!Boss});Combat.Enemies[0].TurnsTaken=Boss?3:2;BeforeHP=Combat.Player.Health;
        // The short release key lasts .0235 game seconds. Diagnostic slow
        // motion preserves real engine ticks and native input while allowing
        // lossless screenshots to observe every key; elapsed is never jumped.
        UGameplayStatics::SetGlobalTimeDilation(this,(ReactionCase==0||ReactionCase==5)?.05f:NormalTimeDilation);
        DodgeRequested.Reset();DodgeRendered.Reset();DodgeCapturePhase=-1;
        const CombatAnimationContext C{Combat.Class,Boss?EnemyKind::Boss:EnemyKind::Guard,false,false};
        SmokeCheck(GetCombatClip(Boss?AnimationId::BossStone:AnimationId::GuardStone,C,ReducedMotion).Duration==2.35f,TEXT("Reduced motion preserves the full readable projectile reaction clock"));
        Pressed=false;DialogueTime=ToastTime=0;Next(17);return;
    }
    if(Stage==17&&SmokeTime-At>.3f){ClickControl(TEXT("defend"));SmokeCheck(Combat.AwaitingReaction()&&Combat.Player.Health==BeforeHP,TEXT("Thrown stone suspends real damage until impact"));Next(18);return;}
    if(Stage==18) {
        if(Combat.AwaitingReaction()&&AnimationIndex==Combat.PendingProjectile().EventIndex) {
            const auto& E=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];const auto Clip=GetCombatClip(E.Type,CombatAnimationContext{Combat.Class,ReactionBoss(ReactionCase)?EnemyKind::Boss:EnemyKind::Guard,false,false},ReducedMotion);
            const float Flight=(AnimationTime/Clip.Duration-Clip.Release)/(Clip.Impact-Clip.Release);
            const bool LateBoundary=ReactionCase>=19;
            // Slow only the narrow observation interval. The native viewport
            // still delivers input; no animation clock or model result is set.
            if(ReactionCase>=7&&Flight>=(LateBoundary?.90f:.65f))UGameplayStatics::SetGlobalTimeDilation(this,.12f);
            const bool BoundaryReady=ReactionCase>=7&&(LateBoundary?(Flight>=.936f&&Flight<=.94f):(Flight>=.70f&&Flight<=.71f));
            if(!Pressed&&(((ReactionCase<3||ReactionCase==5)&&Flight>=.77f&&Flight<=.90f)||(ReactionCase==3&&Flight>=.12f)||BoundaryReady)) {
                if(ReactionCase==0||ReactionCase==3||ReactionCase==5)KeyInput(EKeys::SpaceBar);else if(ReactionCase==1)KeyInput(EKeys::Gamepad_FaceButton_Bottom);else ClickControl(TEXT("dodge"));
                Pressed=true;Capture(FString::Printf(TEXT("09-dodge-input-%d"),ReactionCase));return;
            }
        }
        if(ReactionCase>=7&&DodgeTimeline.Token&&AnimationIndex>=0) {
            const auto Sample=DodgeTimeline.Sample(Time);
            const int Phase=Sample.Clear&&Time>=DodgeTimeline.ImpactAt-.006?0:
                Sample.Recovering?(Sample.Progress>.85f?2:1):-1;
            if(Phase>=0&&!DodgeRequested.Contains(Phase)) {
                DodgeRequested.Add(Phase);DodgeCapturePhase=Phase;Capture(FString::Printf(TEXT("09-concurrent-dodge-%d-phase-%d"),ReactionCase,Phase));
                DodgeCapturePhase=-1;return;
            }
        }
        if((ReactionCase==0||ReactionCase==5)&&AnimationIndex>=0) {
            const auto& Event=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
            if(Event.Type==AnimationId::GuardStone||Event.Type==AnimationId::BossStone) {
                const int Family=Event.Type==AnimationId::BossStone?1:0;
                const auto Pose=SampleAuthoredCombat(Event.Type,{Combat.Class,Family?EnemyKind::Boss:EnemyKind::Guard,false,false},AnimationTime,false,false);
                if(Pose&&!ThrowRequested[Family].Contains(static_cast<int>(Pose.Index))) {Capture(FString::Printf(TEXT("09-throw-%d-key-%d"),Family,static_cast<int>(Pose.Index)));return;}
            }
        }
        if(AnimationIndex<0) {
            UGameplayStatics::SetGlobalTimeDilation(this,NormalTimeDilation);
            const bool ShouldDodge=ReactionCase<3||ReactionCase==5||ReactionCase>=7;
            SmokeCheck(ShouldDodge?Combat.Player.Health==BeforeHP:Combat.Player.Health<BeforeHP,FString::Printf(TEXT("Reaction case%d commits expected real HP"),ReactionCase));
            SmokeCheck(!Combat.AwaitingReaction()&&Combat.Round==1,TEXT("Reaction closes once without extra action"));Capture(FString::Printf(TEXT("10-dodge-result-%d"),ReactionCase));
            if(ReactionCase==0||ReactionCase==5)SmokeCheck(ThrowRendered[ReactionCase==5?1:0].Num()==8,TEXT("Natural thrown-stone action captured all eight complete painted keys"));
            if(ReactionCase>=7) {
                SmokeCheck(Pressed&&DodgeRendered.Num()==3,TEXT("Boundary input has contact, full passage and recovery PNGs for this class/settings case"));
                SmokeCheck(DodgeReplaysSkipped==1,TEXT("Exactly one semantic Dodge replay is suppressed after its real concurrent presentation"));
                SmokeCheck(DodgeUnavailable.IsEmpty(),TEXT("Default unarmed Dodge has no missing geometry/identity/texture fallback"));
            }
            if(++ReactionCase<31)Next(16);else {ReducedMotion=false;Flags.Add(TEXT("weapon"));Next(20);}return;
        }
    }
    if(Stage==20&&SmokeTime-At>.3f) {
        Combat=CombatModel(41);Combat.SetClass(ClassId::Vampire,"Boss transition test");SelectedClass=0;Area=5;
        Encounter(Malediction::Encounter{"unbound","The Unchained",28.5f,15.5f,{EnemyKind::Boss},false});
        Combat.Enemies[0].Health=(Combat.Enemies[0].MaxHealth+1)/2+1;EnemyDisplayHP[0]=static_cast<float>(Combat.Enemies[0].Health);
        BossXP=Combat.Player.XP;DialogueTime=ToastTime=0;Next(22);return;
    }
    if(Stage==22&&SmokeTime-At>.3f){Capture(TEXT("11-boss-first-arena"));Next(221);return;}
    if(Stage==221&&SmokeTime-At>.2f){ClickControl(TEXT("skills"));Next(23);return;}
    if(Stage==23&&SmokeTime-At>.3f){KeyInput(EKeys::One);SmokeCheck(Combat.Round==1&&Combat.BossTransitionPending()&&!Combat.BattleOver(),TEXT("Native skill hits boss phase boundary without killing or paying XP"));Next(24);return;}
    if(Stage==24&&Screen==EDemoScreen::Intro&&StoryChapterId==6&&StoryBeatTime>.3f) {
        SmokeCheck(ActorRenderWitnesses.IsEmpty()&&Combat.Player.XP==BossXP,TEXT("Wall-collapse chapter contains only painting and grants no early XP"));
        BossHP=Combat.Player.Health;BossResource=Combat.Player.Resource;Capture(TEXT("12-boss-wall-collapse"));Next(25);return;
    }
    if(Stage==25&&SmokeTime-At>.3f){
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio"))&&Screen==EDemoScreen::Intro)return;
        if(Screen==EDemoScreen::Intro)KeyInput(EKeys::Escape);
        SmokeCheck(Screen==EDemoScreen::Combat&&Combat.BossSecondPhase()&&!Combat.BossTransitionPending(),TEXT("Wall-collapse chapter returns to second phase combat"));
        SmokeCheck(Combat.Player.Health==BossHP&&Combat.Player.Resource==BossResource&&Combat.Player.XP==BossXP&&Combat.Round==1,TEXT("Arena transition preserves real HP, resource, XP and one-action round"));
        Next(26);return;
    }
    if(Stage==26&&SmokeTime-At>.3f){Capture(TEXT("13-boss-lower-ward"));Next(261);return;}
    if(Stage==261&&SmokeTime-At>.2f){Combat.Enemies[0].Health=1;EnemyDisplayHP[0]=1;ClickControl(TEXT("skills"));Next(27);return;}
    if(Stage==27&&SmokeTime-At>.3f){KeyInput(EKeys::One);SmokeCheck(Combat.BattleOver()&&Combat.Player.XP==BossXP+140,TEXT("Second-phase final blow grants exactly one boss reward"));Next(28);return;}
    if(Stage==28&&AnimationIndex<0&&Screen==EDemoScreen::Explore){StartStoryChapter(7);Next(29);return;}
    if(Stage==29&&SmokeTime-At>.4f){Capture(TEXT("14-island-dawn"));Next(30);return;}
    if(Stage==30&&SmokeTime-At>.4f){
        if(FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio"))&&Screen==EDemoScreen::Intro)return;
        if(Screen==EDemoScreen::Intro)KeyInput(EKeys::Escape);
        SmokeCheck(Screen==EDemoScreen::Ending&&Flags.Contains(TEXT("escaped")),TEXT("Dawn story reaches saved ending"));Next(31);return;
    }
    if(Stage==31&&SmokeTime-At>.3f){SmokeCheck(ActorRenderWitnesses.IsEmpty(),TEXT("Ending summary retains the dawn painting without a composed player actor"));Capture(TEXT("15-painted-ending-summary"));Clash.Pair=0;Next(32);return;}
    if(Stage>=32&&Stage<=38)Camera=Clash.View;
    if(Stage==32&&SmokeTime-At>.25f) {
        Area=4;SetScreen(EDemoScreen::Explore);EncounterCooldown=1000;DialogueTime=ToastTime=0;
        TArray<const Person*> Guards;for(const auto& P:WorldRooms()[4].People)if(P.Kind==EnemyKind::Guard&&!P.OpponentId.empty())Guards.Add(&P);
        SmokeCheck(Guards.IsValidIndex(Clash.Pair),TEXT("Authored gallery supplies two reciprocal faction clashes"));if(!Guards.IsValidIndex(Clash.Pair)){Next(99);return;}
        const Person& Guard=*Guards[Clash.Pair];const Person* Prisoner=nullptr;for(const auto& P:WorldRooms()[4].People)if(P.Id==Guard.OpponentId)Prisoner=&P;
        SmokeCheck(Prisoner!=nullptr,TEXT("Fixture finds the actual paired prisoner"));if(!Prisoner){Next(99);return;}
        Clash.Guard=UTF8_TO_TCHAR(Guard.Id.c_str());Clash.Prisoner=UTF8_TO_TCHAR(Prisoner->Id.c_str());
        for(auto It=Flags.CreateIterator();It;++It)if(It->StartsWith(TEXT("riot_clash_"))&&(It->Contains(Clash.Guard)||It->Contains(Clash.Prisoner)))It.RemoveCurrent();
        Cleared.Remove(Clash.Guard);Cleared.Remove(Clash.Prisoner);Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_open"));
        Clash.View=FVector2D((Guard.X+Prisoner->X)*.5f,(Guard.Y+Prisoner->Y)*.5f);Camera=Clash.View;
        bool Placed=false;for(const FVector2D Offset:{FVector2D(-2.5,2.5),FVector2D(0,3),FVector2D(0,-3),FVector2D(3,0)}) {
            const FVector2D AtWorld=Clash.View+Offset;
            if(Walkable(static_cast<float>(AtWorld.X),static_cast<float>(AtWorld.Y))&&HasInteractionLine(WorldRooms()[4],static_cast<float>(AtWorld.X),static_cast<float>(AtWorld.Y),Guard.X,Guard.Y,true)){Position=AtWorld;Placed=true;break;}
        }
        SmokeCheck(Placed,TEXT("Skirmish observer stands on real reachable floor with line of sight"));
        Clash.Frame=0;Clash.LastContact=-1;Clash.NextCapture=SmokeTime;Clash.PauseChecked=false;Clash.DrawnKeys.Reset();Clash.Contacts.Reset();
        Next(33);return;
    }
    if(Stage==33) {
        EncounterCooldown=1000;const Room& Gallery=WorldRooms()[4];const Person* Guard=nullptr;
        for(const auto& P:Gallery.People)if(Clash.Guard==UTF8_TO_TCHAR(P.Id.c_str()))Guard=&P;
        if(!Guard){SmokeCheck(false,TEXT("Active paired guard retains stable identity"));Next(99);return;}
        const auto State=WorldSkirmishState(Gallery,*Guard);const float Clock=WorldSkirmishTime(*Guard);
        SmokeCheck(Screen==EDemoScreen::Explore&&State.Valid,TEXT("Ambient faction clash advances through actual exploration ticks without starting player battle"));
        if(!Clash.PauseChecked&&Clock>=1.5f) {Clash.PausedClock=Clock;KeyInput(EKeys::Escape);Next(34);return;}
        bool NewDraw=false;
        for(const auto& W:ActorRenderWitnesses)if(W.Id==Clash.Guard||W.Id==Clash.Prisoner) {
            const FString Key=W.Id+TEXT("|")+W.State+TEXT("|")+FString::FromInt(W.Cell);
            if(!Clash.DrawnKeys.Contains(Key))NewDraw=true;
        }
        const bool Contact=State.LastContactIndex>Clash.LastContact;
        if((Contact||(NewDraw&&Clash.Frame<64))&&SmokeTime>=Clash.NextCapture) {
            Clash.LastContact=State.LastContactIndex;Clash.NextCapture=SmokeTime+.10f;
            Capture(FString::Printf(TEXT("16-skirmish-%d-frame-%03d"),Clash.Pair,Clash.Frame++));return;
        }
        if(State.Finished) {
            Clash.Loser=UTF8_TO_TCHAR(State.LoserId.c_str());const Person* Lost=nullptr;for(const auto& P:Gallery.People)if(P.Id==State.LoserId)Lost=&P;
            SmokeCheck(Lost&&Cleared.Contains(Clash.Loser),TEXT("Finite skirmish persists only its defeated actor as cleared"));
            if(Lost){const auto Corpse=WorldSkirmishState(Gallery,*Lost);Clash.Corpse=FVector2D(Corpse.WorldX,Corpse.WorldY);}
            SmokeCheck(Clash.Contacts.Num()==(State.WinnerId==Guard->Id?5:6),TEXT("Every guard-first exchange has an actual rendered contact/reaction capture"));
            for(const FString& Id:{Clash.Guard,Clash.Prisoner}) {
                int Attack=0,Walk=0,Hurt=0,Death=0;
                for(const FString& K:Clash.DrawnKeys)if(K.StartsWith(Id+TEXT("|"))) {Attack+=K.Contains(TEXT("|SkirmishAttack|"));Walk+=K.Contains(TEXT("|SkirmishWalk|"));Hurt+=K.Contains(TEXT("|SkirmishHurt|"));Death+=K.Contains(TEXT("|SkirmishDeath|"));}
                SmokeCheck(Attack>=4&&Walk>=2&&Hurt>=2,TEXT("Both actual rendered identities use distinct painted approach, attack and hurt keys"));
                if(Id==Clash.Loser)SmokeCheck(Death>=4,TEXT("Actual loser traverses distinct death drawings before retained corpse"));
            }
            auto Summary=MakeShared<FJsonObject>();Summary->SetStringField(TEXT("guard"),Clash.Guard);Summary->SetStringField(TEXT("prisoner"),Clash.Prisoner);Summary->SetStringField(TEXT("loser"),Clash.Loser);
            Summary->SetNumberField(TEXT("clock"),Clock);Summary->SetNumberField(TEXT("contacts"),Clash.Contacts.Num());Summary->SetNumberField(TEXT("distinctRenderedKeys"),Clash.DrawnKeys.Num());Clash.Summaries.Add(MakeShared<FJsonValueObject>(Summary));
            Capture(FString::Printf(TEXT("17-skirmish-%d-completed-corpse"),Clash.Pair));Next(35);return;
        }
        if(SmokeTime-At>65){SmokeCheck(false,TEXT("Each visible clash reaches a finite outcome"));Next(99);}return;
    }
    if(Stage==34&&SmokeTime-At>.45f) {
        const Person* Guard=nullptr;for(const auto& P:WorldRooms()[4].People)if(Clash.Guard==UTF8_TO_TCHAR(P.Id.c_str()))Guard=&P;
        SmokeCheck(Screen==EDemoScreen::Pause&&Guard&&FMath::Abs(WorldSkirmishTime(*Guard)-Clash.PausedClock)<.0001f,TEXT("Native Escape pauses the shared ambient fight clock without hidden damage"));
        KeyInput(EKeys::Escape);Clash.PauseChecked=true;SmokeCheck(Screen==EDemoScreen::Explore,TEXT("Native Escape resumes the same faction exchange"));Next(33);return;
    }
    if(Stage==35&&SmokeTime-At>.2f){KeyInput(EKeys::F5);SmokeCheck(SaveFailureNotice.IsEmpty(),TEXT("Native F5 saves the completed skirmish aftermath"));Next(36);return;}
    if(Stage==36&&SmokeTime-At>.2f) {
        Cleared.Remove(Clash.Loser);for(auto It=Flags.CreateIterator();It;++It)if(It->StartsWith(TEXT("riot_clash_"))&&(It->Contains(Clash.Guard)||It->Contains(Clash.Prisoner)))It.RemoveCurrent();
        KeyInput(EKeys::F9);EncounterCooldown=1000;Camera=Clash.View;Next(37);return;
    }
    if(Stage==37&&SmokeTime-At>.35f) {
        const Person* Lost=nullptr;for(const auto& P:WorldRooms()[4].People)if(Clash.Loser==UTF8_TO_TCHAR(P.Id.c_str()))Lost=&P;
        const auto State=Lost?WorldSkirmishState(WorldRooms()[4],*Lost):WorldSkirmishMotion{};
        SmokeCheck(Screen==EDemoScreen::Explore&&Area==4&&State.Finished&&State.Defeated&&Cleared.Contains(Clash.Loser)&&FVector2D(State.WorldX,State.WorldY).Equals(Clash.Corpse,.001),TEXT("Native F9 restores exact permanent corpse position and finished fight without resurrection"));
        SmokeCheck(ActorRenderWitnesses.ContainsByPredicate([&](const FActorRenderWitness& W){return W.Id==Clash.Loser&&W.Authored&&W.Visible&&W.State==TEXT("SkirmishDeath");}),TEXT("Loaded corpse is really drawn using authored death pixels"));
        Capture(FString::Printf(TEXT("18-skirmish-%d-reloaded-corpse"),Clash.Pair));Next(38);return;
    }
    if(Stage==38&&SmokeTime-At>.2f){if(++Clash.Pair<2)Next(32);else {Index=0;Next(50);}return;}
    struct FSceneryCase {int Area;const TCHAR* Id;FVector2D View,Player;};
    const FSceneryCase Scenery[]={
        {0,TEXT("north-occupied-cells"),FVector2D(41.5,13.5),FVector2D(41.5,17.5)},
        {0,TEXT("south-occupied-cells"),FVector2D(28.5,25.5),FVector2D(28.5,19.5)},
        {0,TEXT("player-bed-and-candle"),FVector2D(9.5,9.5),FVector2D(9.5,10.5)},
        {2,TEXT("infirmary-beds-medicine"),FVector2D(13.5,29.5),FVector2D(15.5,30.5)},
        {2,TEXT("infirmary-memorial-candles"),FVector2D(27.5,18.5),FVector2D(27.5,21.5)},
        {3,TEXT("armory-racks-reserve"),FVector2D(15.5,8.5),FVector2D(17.5,10.5)},
        {3,TEXT("armory-eastern-racks"),FVector2D(33.5,8.5),FVector2D(31.5,10.5)},
        {3,TEXT("east-wall-mounted-candle"),FVector2D(7.5,28.5),FVector2D(6.5,28.5)},
        {1,TEXT("receiving-ledger-and-cargo-arrival"),FVector2D(8.5,18.5),FVector2D(5.5,18.5)},
        {4,TEXT("gallery-barricade-and-fallen-watchman-arrival"),FVector2D(8.5,18.5),FVector2D(5.5,18.5)},
        {5,TEXT("medical-screen-and-wash-station-arrival"),FVector2D(8.5,18.5),FVector2D(5.5,18.5)}};
    if(Stage==50&&SmokeTime-At>.2f) {
        const auto& C=Scenery[Index];Area=C.Area;Position=C.Player;Camera=C.View;EncounterCooldown=1000;DialogueTime=ToastTime=0;SetScreen(EDemoScreen::Explore);
        SmokeCheck(Walkable(static_cast<float>(Position.X),static_cast<float>(Position.Y)),TEXT("Close scenery fixture uses real walkable floor"));Next(51);return;
    }
    if(Stage==51) {
        const auto& C=Scenery[Index];Camera=C.View;EncounterCooldown=1000;if(SmokeTime-At<.25f)return;
        const auto& Room=WorldRooms()[static_cast<size_t>(Area)];
        for(const auto& Prop:Room.Props) {
            if(Prop.AtlasCell==6)SmokeCheck(Area==3,TEXT("Weapon rack exists only in the armory"));
            if(Area==0&&Prop.AtlasCell==11)SmokeCheck(!IsOccupiedCellInterior(static_cast<int>(Prop.X),static_cast<int>(Prop.Y)),TEXT("Occupied cell contains no supply chest"));
        }
        if(Area==0)for(int Y=0;Y<Room.Height;++Y)for(int X=0;X<Room.Width;++X)if(IsOpeningCellDoorway(X,Y))SmokeCheck(!Walkable(X+.5f,Y+.5f),TEXT("Only the player's gate opens; every occupied auxiliary threshold remains barred"));
        SmokeCheck(UntexturedPrimitiveCount==0&&TexturedVisualCount>0,TEXT("Close room view contains textured presentation without untextured placeholder primitives"));
        Capture(FString::Printf(TEXT("19-scenery-%02d-%s"),Index,C.Id));Next(52);return;
    }
    if(Stage==52&&SmokeTime-At>.2f){if(++Index<static_cast<int>(UE_ARRAY_COUNT(Scenery)))Next(50);else {Purpose.Route=0;Next(53);}return;}
    if(Stage==53) {
        ReleasePurposeKeys();
        if(Purpose.Route>=6){Next(99);return;}
        // Initial positions and goals are fixtures. All progress between them
        // is produced by held viewport keys through the ordinary game tick.
        Purpose.Steps.Reset();Purpose.Samples.Reset();Purpose.Step=0;Purpose.StepStarted=false;Purpose.PropId.Empty();
        SelectedClass=Head=Complexion=Accent=0;Build=1;Combat.SetClass(ClassId::Vampire,"World purpose review");Combat.Unarmed=true;
        Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));
        EncounterCooldown=1000;Dialogue.Empty();Toast.Empty();DialogueTime=ToastTime=0;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);
        if(Purpose.Route<2) {
            Area=Purpose.Route==0?1:2;Purpose.Id=Purpose.Route==0?TEXT("straw-cot-both-ends"):TEXT("infirmary-bed-both-ends");
            Purpose.PropId=Purpose.Route==0?TEXT("passage_cot"):TEXT("vigil_cot");Purpose.LongX=Purpose.Route==1;
            const Prop* Bed=nullptr;for(const auto& Prop:WorldRooms()[static_cast<size_t>(Area)].Props)if(UTF8_TO_TCHAR(Prop.Id.c_str())==Purpose.PropId)Bed=&Prop;
            SmokeCheck(Bed&&Bed->Blocking&&Bed->HalfExtentX>0&&Bed->HalfExtentY>0,TEXT("Native bed fixture uses the new measured rectangular floor footprint"));
            if(!Bed){Next(99);return;}
            Purpose.View=FVector2D(Bed->X,Bed->Y);
            const double ClearX=Bed->HalfExtentX+.19+.30,ClearY=Bed->HalfExtentY+.12+.30;
            auto Local=[&](double Across,double Along){return Purpose.View+(Purpose.LongX?FVector2D(Along*ClearX,Across*ClearY):FVector2D(Across*ClearX,Along*ClearY));};
            Purpose.Start=Local(0,-1);
            Purpose.Steps.Add({Purpose.View,true}); // Physically press the first end.
            Purpose.Steps.Add({Purpose.Start,false});
            Purpose.Steps.Add({Local(-1,-1),false});Purpose.Steps.Add({Local(-1,1),false});Purpose.Steps.Add({Local(0,1),false});
            Purpose.Steps.Add({Purpose.View,true}); // Physically press the opposite end.
            Purpose.Steps.Add({Local(0,1),false});Purpose.Steps.Add({Local(1,1),false});Purpose.Steps.Add({Local(1,-1),false});Purpose.Steps.Add({Purpose.Start,false});
        } else if(Purpose.Route==2) {
            Area=0;Purpose.Id=TEXT("starter-cell-escape-aisle");Purpose.Start=FVector2D(9.5,9.5);Purpose.View=FVector2D(10.5,13.5);
            for(const FVector2D& Goal:{FVector2D(9.5,10.5),FVector2D(9.5,12.5),FVector2D(9.5,15.5),FVector2D(9.5,18.5),FVector2D(12.5,18.5)})Purpose.Steps.Add({Goal,false});
        } else {
            Area=Purpose.Route==3?1:Purpose.Route==4?4:5;
            Purpose.Id=Purpose.Route==3?TEXT("receiving-ordinary-bypass"):Purpose.Route==4?TEXT("gallery-ordinary-bypass"):TEXT("medical-ordinary-bypass");
            Purpose.Start=FVector2D(4.5,18.5);Purpose.View=FVector2D(9.5,18.5);
            for(const FVector2D& Goal:{FVector2D(7.5,18.5),FVector2D(11.5,18.5),FVector2D(14.5,18.5)})Purpose.Steps.Add({Goal,false});
        }
        Position=Purpose.Start;Camera=Purpose.View;PlayerGait={};Purpose.Last=Position;
        const bool StartSafe=Walkable(static_cast<float>(Position.X),static_cast<float>(Position.Y));
        SmokeCheck(StartSafe,Purpose.Id+TEXT(": initial fixture stands on real body-clear floor"));
        if(!StartSafe){Next(99);return;}
        Capture(FString::Printf(TEXT("20-route-%d-%s-start"),Purpose.Route,*Purpose.Id));Next(54);return;
    }
    if(Stage==54) {
        Camera=Purpose.View;EncounterCooldown=1000;
        if(!Purpose.Steps.IsValidIndex(Purpose.Step)||Screen!=EDemoScreen::Explore) {ReleasePurposeKeys();SmokeCheck(false,TEXT("Traversal fixture remains in ordinary exploration with a valid waypoint"));Next(99);return;}
        const auto& Step=Purpose.Steps[Purpose.Step];
        if(!Purpose.StepStarted){Purpose.StepStarted=true;Purpose.StepStart=Purpose.Last=Position;Purpose.LastAdvance=At=SmokeTime;SteerPurposeKeys(Step.Target);return;}
        const bool Safe=Walkable(static_cast<float>(Position.X),static_cast<float>(Position.Y));
        SmokeCheck(Safe,Purpose.Id+TEXT(": actual moving body never enters a blocked floor or furnishing"));
        if(!Safe){ReleasePurposeKeys();Next(99);return;}
        const double Advance=Step.Blocked?FMath::Abs(Purpose.LongX?Position.X-Purpose.Last.X:Position.Y-Purpose.Last.Y):FVector2D::Distance(Position,Purpose.Last);
        if(Advance>.002)Purpose.LastAdvance=SmokeTime;Purpose.Last=Position;
        auto Sample=MakeShared<FJsonObject>();Sample->SetNumberField(TEXT("step"),Purpose.Step);Sample->SetNumberField(TEXT("time"),SmokeTime);
        Sample->SetNumberField(TEXT("x"),Position.X);Sample->SetNumberField(TEXT("y"),Position.Y);Sample->SetNumberField(TEXT("distance"),PlayerGait.Distance);
        Sample->SetBoolField(TEXT("moving"),Moving);Sample->SetBoolField(TEXT("bodyClear"),Safe);TArray<TSharedPtr<FJsonValue>> Keys;
        for(const FKey& Key:Purpose.Held)Keys.Add(MakeShared<FJsonValueString>(Key.ToString()));Sample->SetArrayField(TEXT("heldViewportKeys"),Keys);Purpose.Samples.Add(MakeShared<FJsonValueObject>(Sample));
        const bool Reached=!Step.Blocked&&FVector2D::Distance(Position,Step.Target)<.07;
        const bool ProbeDone=Step.Blocked&&SmokeTime-At>=1.f;
        if(Reached||ProbeDone) {
            ReleasePurposeKeys();
            if(ProbeDone) {
                const Prop* Bed=nullptr;for(const auto& Prop:WorldRooms()[static_cast<size_t>(Area)].Props)if(UTF8_TO_TCHAR(Prop.Id.c_str())==Purpose.PropId)Bed=&Prop;
                const double LongClear=Bed?(Purpose.LongX?Bed->HalfExtentX+.19:Bed->HalfExtentY+.12):0;
                const double Along=Purpose.LongX?Position.X-Step.Target.X:Position.Y-Step.Target.Y;
                const double Across=Purpose.LongX?Position.Y-Step.Target.Y:Position.X-Step.Target.X;
                const double Initial=Purpose.LongX?Purpose.StepStart.X-Step.Target.X:Purpose.StepStart.Y-Step.Target.Y;
                const bool Blocked=Bed&&Along*Initial>0&&FMath::Abs(Along)>=LongClear-.002&&FMath::Abs(Along)<LongClear+.09&&FMath::Abs(Across)<.10&&FVector2D::Distance(Position,Purpose.StepStart)>.15&&SmokeTime-Purpose.LastAdvance>.20f;
                SmokeCheck(Blocked,Purpose.Id+TEXT(": held native input advances to the measured bed end and stops outside player-expanded bounds"));
                if(!Blocked){Next(99);return;}++Purpose.BlockedEnds;
            }
            Next(55);return;
        }
        if(SmokeTime-At>5.f){ReleasePurposeKeys();SmokeCheck(false,Purpose.Id+TEXT(": ordinary waypoint must be reachable through native movement within five seconds"));Next(99);return;}
        SteerPurposeKeys(Step.Target);return;
    }
    if(Stage==55) {
        Camera=Purpose.View;EncounterCooldown=1000;ReleasePurposeKeys();if(SmokeTime-At<.15f)return;
        Capture(FString::Printf(TEXT("20-route-%d-%s-step-%02d"),Purpose.Route,*Purpose.Id,Purpose.Step));Next(56);return;
    }
    if(Stage==56) {
        Camera=Purpose.View;ReleasePurposeKeys();
        if(++Purpose.Step<Purpose.Steps.Num()){Purpose.StepStarted=false;Next(54);return;}
        auto Route=MakeShared<FJsonObject>();Route->SetStringField(TEXT("id"),Purpose.Id);Route->SetNumberField(TEXT("area"),Area);Route->SetNumberField(TEXT("waypoints"),Purpose.Steps.Num());
        Route->SetNumberField(TEXT("startX"),Purpose.Start.X);Route->SetNumberField(TEXT("startY"),Purpose.Start.Y);Route->SetNumberField(TEXT("endX"),Position.X);Route->SetNumberField(TEXT("endY"),Position.Y);
        Route->SetArrayField(TEXT("actualMovementSamples"),Purpose.Samples);Purpose.Routes.Add(MakeShared<FJsonValueObject>(Route));++Purpose.Completed;++Purpose.Route;Next(53);return;
    }
    if(Stage==99) {
        ReleasePurposeKeys();
        UGameplayStatics::SetGlobalTimeDilation(this,NormalTimeDilation);
        if(Recording){UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("Vaneclift-master"),Directory);FApp::SetVolumeMultiplier(PreviousVolume);FApp::SetUnfocusedVolumeMultiplier(PreviousUnfocused);Recording=false;}
        SmokeCheck(SmokeQueuedCaptures==SmokeCapturedDraws&&SmokeInvalidCaptures==0,TEXT("All queued captures bind actual native HUD draws"));
        SmokeCheck(Purpose.Completed==6&&Purpose.BlockedEnds==4&&Purpose.ArrivalViews==3,TEXT("World-purpose review completes both bed-end pairs, both full bypass loops, the starter escape aisle, three arrival bypasses and three actual arrival views"));
        auto R=MakeShared<FJsonObject>();R->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());R->SetNumberField(TEXT("checks"),SmokeChecks);R->SetNumberField(TEXT("width"),Viewport?Viewport->GetSizeXY().X:0);R->SetNumberField(TEXT("height"),Viewport?Viewport->GetSizeXY().Y:0);R->SetArrayField(TEXT("captures"),Captures);
        TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& E:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(E));R->SetArrayField(TEXT("errors"),Errors);
        R->SetStringField(TEXT("reviewSubset"),WorldPurposeOnly?TEXT("world-purpose"):TEXT("complete-vaneclift"));
        R->SetStringField(TEXT("scope"),WorldPurposeOnly?TEXT("Focused world-purpose review only: initial fixture placement followed by actual held viewport keys around both ends of straw cot and infirmary bed, starter escape aisle, three ordinary arrival bypasses and close functional arrival views. No story, combat or audio acceptance is claimed; visual clipping and purpose still require direct PNG review."):
            TEXT("Actual Unreal viewport input; story/ending paintings; locked-cell key sequence; local map; d20 choice; seven guard/boss projectile outcomes and all eight throw keys under diagnostic time dilation; real-tick paired faction fights with exact-PNG authored/contact witnesses, pause and save/reload corpse persistence; close prison furnishing/arrival views and native bed-end, starter aisle and ordinary bypass traversal. Direct visual/audio review remains necessary."));
        R->SetNumberField(TEXT("worldLayoutVersion"),WorldLayoutVersion);R->SetNumberField(TEXT("worldPurposeCompletedRoutes"),Purpose.Completed);R->SetNumberField(TEXT("worldPurposeBlockedEnds"),Purpose.BlockedEnds);R->SetNumberField(TEXT("worldPurposeArrivalViews"),Purpose.ArrivalViews);R->SetArrayField(TEXT("worldPurposeRoutes"),Purpose.Routes);
        R->SetArrayField(TEXT("audioEvents"),AudioEvents);R->SetBoolField(TEXT("fullStoryAudio"),!WorldPurposeOnly&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionFullStoryAudio")));R->SetNumberField(TEXT("recordingDuration"),RecordingStarted>0?FPlatformTime::Seconds()-RecordingStarted:0);
        R->SetArrayField(TEXT("skirmishSummaries"),Clash.Summaries);
        R->SetNumberField(TEXT("guardThrowKeys"),ThrowRendered[0].Num());R->SetNumberField(TEXT("bossThrowKeys"),ThrowRendered[1].Num());R->SetNumberField(TEXT("throwCaptureTimeDilation"),.05);
        FString JSON;FJsonSerializer::Serialize(R,TJsonWriterFactory<>::Create(&JSON));FFileHelper::SaveStringToFile(JSON,*(Directory/TEXT("Vaneclift-review.json")));SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);
    }
}
