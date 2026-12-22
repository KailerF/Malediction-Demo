// Integration candidate only. Copy into Source/Malediction after the hooks in
// integration.txt are applied. This file is not compiled by the current game.
#include "MaledictionGame.h"
#include "AuthoredAnimation.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerInput.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Slate/SceneViewport.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
using namespace Malediction;

void AMaledictionHUD::SmokeRunTick()
{
    struct FRunCase {FString Id;int Class=0,Head=0,Facing=1;bool Stick=false,Blocked=false;};
    static TArray<FRunCase> RunCases;
    static TArray<TSharedPtr<FJsonValue>> RunResults,RunFrames;
    static int RunIndex=-1;
    static float RunStarted=-1,RunNextCapture=0,RunDuration=0;
    static FString RunDirectory,RunExpectedBank;
    static bool RunExpectedAvailable=false;
    UGameViewportClient* RunClient=GetWorld()->GetGameViewport();
    FSceneViewport* RunViewport=RunClient?RunClient->GetGameViewport():nullptr;
    const FInputDeviceId RunDevice=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto RunAxis=[&](FKey Key,float Desired) {
        float Raw=Desired;FInputAxisProperties Properties;
        const auto* Controller=GetOwningPlayerController();
        if(Desired!=0&&Controller&&Controller->PlayerInput&&Controller->PlayerInput->GetAxisProperties(Key,Properties)
            &&Properties.Sensitivity>SMALL_NUMBER&&Properties.Exponent>SMALL_NUMBER) {
            const float Value=(Properties.bInvert?-Desired:Desired)/Properties.Sensitivity;
            Raw=FMath::Sign(Value)*(Properties.DeadZone+(1-Properties.DeadZone)*FMath::Pow(FMath::Abs(Value),1/Properties.Exponent));
        }
        if(RunViewport)RunViewport->OnAnalogValueChanged(RunViewport->GetCachedGeometry(),FAnalogInputEvent(Key,FModifierKeysState(),RunDevice,false,0,0,FMath::Clamp(Raw,-1.f,1.f)));
    };
    auto RunShift=[&](bool Held) {
        if(!RunViewport)return;
        const auto* Controller=GetOwningPlayerController();
        if(Controller&&Controller->IsInputKeyDown(EKeys::LeftShift)==Held)return;
        const FKeyEvent Event(EKeys::LeftShift,FModifierKeysState(),RunDevice,false,0,0);
        if(Held)RunViewport->OnKeyDown(RunViewport->GetCachedGeometry(),Event);
        else RunViewport->OnKeyUp(RunViewport->GetCachedGeometry(),Event);
    };
    auto RunNeutral=[&](){RunAxis(EKeys::Gamepad_LeftX,0);RunAxis(EKeys::Gamepad_LeftY,0);RunShift(false);};
    if(RunIndex<0) {
        if(SmokeTime<1)return;
        const bool Pilot=FParse::Param(FCommandLine::Get(),TEXT("MaledictionRunPilot"));
        for(int ClassIndex=0;ClassIndex<(Pilot?1:3);++ClassIndex)for(int HeadIndex=0;HeadIndex<(Pilot?1:4);++HeadIndex)for(int View=0;View<4;++View) {
            FRunCase Entry;Entry.Class=ClassIndex;Entry.Head=HeadIndex;Entry.Facing=View;Entry.Stick=View>=2;
            Entry.Id=FString::Printf(TEXT("class%d-head%d-view%d-%s"),ClassIndex,HeadIndex,View,Entry.Stick?TEXT("stick"):TEXT("shift"));RunCases.Add(Entry);
        }
        FRunCase Blocked;Blocked.Id=TEXT("class0-head0-east-blocked");Blocked.Stick=true;Blocked.Blocked=true;RunCases.Add(Blocked);
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\")))Tag=TEXT("Run-Native");
        RunDirectory=FPaths::ProjectSavedDir()/TEXT("RunReview")/Tag;IFileManager::Get().MakeDirectory(*RunDirectory,true);
        SmokeBeginCaptureBinding();RunIndex=0;SmokeAuthoredBankReview=-1;SmokeAtlasReview=-1;ReducedMotion=false;Brightness=1;
    }
    if(RunIndex>=RunCases.Num()) {
        RunNeutral();if(SmokePendingCapture.IsValid())return;
        SmokeCheck(SmokeCapturedDraws==SmokeQueuedCaptures&&SmokeInvalidCaptures==0,TEXT("Every Run PNG binds its actual native draw"));
        auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("reviewType"),TEXT("authored-run-transitions"));
        Report->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Report->SetBoolField(TEXT("visualAccepted"),false);
        Report->SetNumberField(TEXT("checks"),SmokeChecks);Report->SetNumberField(TEXT("invalidCaptures"),SmokeInvalidCaptures);
        Report->SetNumberField(TEXT("queuedCaptures"),SmokeQueuedCaptures);Report->SetNumberField(TEXT("capturedDraws"),SmokeCapturedDraws);
        Report->SetBoolField(TEXT("pilotOnly"),FParse::Param(FCommandLine::Get(),TEXT("MaledictionRunPilot")));
        const auto Size=RunViewport?RunViewport->GetSizeXY():FIntPoint::ZeroValue;
        Report->SetNumberField(TEXT("renderWidth"),Size.X);Report->SetNumberField(TEXT("renderHeight"),Size.Y);Report->SetArrayField(TEXT("cases"),RunResults);
        TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Report->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(RunDirectory/TEXT("Run-review.json")));
        SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
    }
    const auto& Case=RunCases[RunIndex];
    if(RunStarted<0) {
        RunNeutral();SelectedClass=Case.Class;Head=Case.Head;Complexion=0;Accent=0;CharacterName=TEXT("Run diagnostic");BeginCharacter();
        Area=1;Flags.Add(TEXT("cell_open"));Flags.Add(TEXT("riot"));Flags.Remove(TEXT("weapon"));Combat.Unarmed=true;
        Cleared.Empty();Dialogue.Empty();Toast.Empty();DialogueTime=0;ToastTime=0;EncounterCooldown=1000;AnimationIndex=-1;
        PlayerTraversalState={};PlayerTraversal={};PlayerTraversalPose={};SetScreen(EDemoScreen::Explore);Facing=Case.Facing;RunFrames.Empty();
        CombatAnimationContext Context{};Context.Player=true;Context.Class=static_cast<ClassId>(Case.Class);
        const auto Expected=ResolveAuthoredTraversal(Context,static_cast<AuthoredDirection>(Case.Facing),{true,true,0},true,Case.Head);
        RunExpectedAvailable=Expected.RunAvailable;RunExpectedBank=Expected.RunAvailable?UTF8_TO_TCHAR(AuthoredBankKey(*Expected.MovingBank)):TEXT("");
        RunDuration=Case.Blocked?1.4f:Expected.RunAvailable?FMath::Max(2.4f,2.15f*AuthoredLocomotionStride(*Expected.MovingBank)/3.2f):1.2f;
        const FVector2D Delta=Case.Facing==0?FVector2D(0,1):Case.Facing==1?FVector2D(1,0):Case.Facing==2?FVector2D(0,-1):FVector2D(-1,0);
        const auto& Room=WorldRooms()[1];bool Found=false;
        for(int Y=3;Y<Room.Height-3&&!Found;++Y)for(int X=4;X<Room.Width-4&&!Found;++X) {
            const FVector2D Start(X+(Case.Blocked?.99:.5),Y+.5);
            bool Clear=Walkable(static_cast<float>(Start.X),static_cast<float>(Start.Y));
            if(Case.Blocked)Clear=Clear&&!Walkable(static_cast<float>(Start.X+.04),static_cast<float>(Start.Y));
            else for(float Travel=0;Clear&&Travel<3.2f*(RunDuration+.85f)+1.5f;Travel+=.1f)
                Clear=Walkable(static_cast<float>(Start.X+Delta.X*Travel),static_cast<float>(Start.Y+Delta.Y*Travel));
            if(Clear){Position=Start;Camera=Position;Found=true;}
        }
        SmokeCheck(Found,Case.Id+TEXT(": legal native movement/collision fixture exists"));
        IFileManager::Get().MakeDirectory(*(RunDirectory/Case.Id),true);RunStarted=SmokeTime;RunNextCapture=SmokeTime+.2f;return;
    }
    const float Elapsed=SmokeTime-RunStarted;
    FString Stage=TEXT("idle");float StageTime=Elapsed;
    if(Case.Blocked){if(Elapsed>=.4f){Stage=TEXT("blocked");StageTime=Elapsed-.4f;}}
    else if(Elapsed<.4f){}
    else if(Elapsed<.9f){Stage=TEXT("walk");StageTime=Elapsed-.4f;}
    else if(Elapsed<1.2f){Stage=TEXT("stop-before-run");StageTime=Elapsed-.9f;}
    else if(Elapsed<1.2f+RunDuration){Stage=TEXT("run");StageTime=Elapsed-1.2f;}
    else if(Elapsed<1.65f+RunDuration){Stage=TEXT("stop-after-run");StageTime=Elapsed-1.2f-RunDuration;}
    else if(Elapsed<2.4f+RunDuration){Stage=TEXT("restart");StageTime=Elapsed-1.65f-RunDuration;}
    else {Stage=TEXT("final-stop");StageTime=Elapsed-2.4f-RunDuration;}
    const bool WantsMove=Stage==TEXT("walk")||Stage==TEXT("run")||Stage==TEXT("restart")||Stage==TEXT("blocked");
    const bool WantsRun=WantsMove&&Stage!=TEXT("walk");
    if(WantsMove) {
        static const FVector2D Axes[]={FVector2D(-1,-.5),FVector2D(1,-.5),FVector2D(1,.5),FVector2D(-1,.5)};
        const auto Axis=Axes[Case.Facing].GetSafeNormal()*(WantsRun&&Case.Stick?1.f:.6f);
        RunAxis(EKeys::Gamepad_LeftX,static_cast<float>(Axis.X));RunAxis(EKeys::Gamepad_LeftY,static_cast<float>(Axis.Y));RunShift(WantsRun&&!Case.Stick);
    }else RunNeutral();
    const bool Done=Elapsed>(Case.Blocked?1.8f:RunDuration+2.9f);
    if(Done) {
        RunNeutral();if(SmokePendingCapture.IsValid())return;
        auto Result=MakeShared<FJsonObject>();Result->SetStringField(TEXT("id"),Case.Id);Result->SetNumberField(TEXT("class"),Case.Class);Result->SetNumberField(TEXT("head"),Case.Head);Result->SetNumberField(TEXT("facing"),Case.Facing);
        Result->SetBoolField(TEXT("stick"),Case.Stick);Result->SetBoolField(TEXT("blocked"),Case.Blocked);Result->SetBoolField(TEXT("expectedRunAvailable"),RunExpectedAvailable);
        Result->SetStringField(TEXT("expectedRunBank"),RunExpectedBank);Result->SetArrayField(TEXT("frames"),RunFrames);RunResults.Add(MakeShared<FJsonValueObject>(Result));
        ++RunIndex;RunStarted=-1;return;
    }
    if(SmokeTime>=RunNextCapture&&!SmokePendingCapture.IsValid()) {
        const FString Relative=Case.Id/FString::Printf(TEXT("%04d.png"),RunFrames.Num());auto Frame=MakeShared<FJsonObject>();
        Frame->SetStringField(TEXT("file"),Relative);Frame->SetStringField(TEXT("captureActor"),TEXT("player"));Frame->SetNumberField(TEXT("time"),Elapsed);Frame->SetNumberField(TEXT("stageTime"),StageTime);Frame->SetStringField(TEXT("stage"),Stage);
        Frame->SetNumberField(TEXT("worldX"),Position.X);Frame->SetNumberField(TEXT("worldY"),Position.Y);Frame->SetNumberField(TEXT("distance"),PlayerGait.Distance);
        Frame->SetBoolField(TEXT("moving"),Moving);Frame->SetBoolField(TEXT("actualRunRequested"),PlayerTraversal.RunRequested);Frame->SetBoolField(TEXT("actualMissingRun"),PlayerTraversal.MissingRun);
        Frame->SetNumberField(TEXT("actualSpeedScale"),PlayerTraversal.SpeedScale);Frame->SetNumberField(TEXT("actualAction"),static_cast<int>(PlayerTraversal.Action));Frame->SetNumberField(TEXT("phaseOriginDistance"),PlayerTraversalState.OriginDistance);
        Frame->SetStringField(TEXT("toast"),Toast);Frame->SetNumberField(TEXT("toastTime"),ToastTime);
        RunFrames.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(RunDirectory/Relative,Frame);RunNextCapture=SmokeTime+.04f;
    }
}
