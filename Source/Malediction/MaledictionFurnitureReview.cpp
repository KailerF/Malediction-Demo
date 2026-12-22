#include "MaledictionGame.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include <algorithm>
using namespace Malediction;

// Candidate integration: declared in the HUD; invoked only at the end of the
// full smoke station tour. Its callback is the existing native processed-axis
// adapter, whose sole ON_SCOPE_EXIT owner submits actual viewport analog events.
bool AMaledictionHUD::SmokeFurnitureReviewTick(float Delta,TFunctionRef<void(FKey,float)> NativeProcessedAnalog)
{
    struct FState {
        int Case=0,Phase=0,ChecksAt=0,ErrorsAt=0,Samples=0;
        float Elapsed=0,MaximumDelta=0,FootstepAt=0;
        bool Begun=false,Done=false,SetupValid=false;
        int SavedArea=0,SavedHealth=0,SavedXP=0,SavedResource=0,SavedDraughts=0,SavedTonics=0;
        FVector2D Start,Blocked,Axis,Requested,End,SavedPosition,SavedCamera;
        WorldGaitState SavedGait;double StartGait=0,BlockedGait=0;
        TSet<FString> SavedFlags,SavedCleared;
        FString Directory,Id,PewId,FootstepCue;
        const Prop* Pew=nullptr;
        TSharedPtr<FJsonObject> Current;
        TArray<TSharedPtr<FJsonValue>> Cases,Frames,Motion;
    };
    static FState R;
    auto Neutral=[&](){NativeProcessedAnalog(EKeys::Gamepad_LeftX,0);NativeProcessedAnalog(EKeys::Gamepad_LeftY,0);};
    auto Hold=[&](FVector2D World){
        R.Requested=FVector2D(World.X-World.Y,-(World.X+World.Y)*.5);
        NativeProcessedAnalog(EKeys::Gamepad_LeftX,static_cast<float>(R.Requested.X));
        NativeProcessedAnalog(EKeys::Gamepad_LeftY,static_cast<float>(R.Requested.Y));
    };
    auto Phase=[&](int Next){R.Phase=Next;R.Elapsed=0;R.MaximumDelta=0;};
    auto XY=[](const FVector2D& P){TArray<TSharedPtr<FJsonValue>> V;V.Add(MakeShared<FJsonValueNumber>(P.X));V.Add(MakeShared<FJsonValueNumber>(P.Y));return V;};
    auto Capture=[&](){
        if(SmokePendingCapture.IsValid())return false;
        auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("case"),R.Id);Frame->SetStringField(TEXT("phase"),R.Case<8?TEXT("held-against-measured-pew"):TEXT("native-clear-bypass-end"));
        Frame->SetArrayField(TEXT("position"),XY(Position));Frame->SetStringField(TEXT("pewId"),R.PewId);Frame->SetNumberField(TEXT("acceptedDistance"),PlayerGait.Distance);
        Frame->SetNumberField(TEXT("sampleHUDDrawFrame"),static_cast<double>(LastHUDDrawFrame));
        const FVector4* B=WorldDressingDrawBounds.Find(R.PewId);
        const bool Visible=B&&B->X>=0&&B->Y>=76&&B->Z<=1280&&B->W<=646;
        SmokeCheck(Visible,R.Id+TEXT(": actual relevant pew drawing is fully inside the play viewport"));
        if(B){TArray<TSharedPtr<FJsonValue>> Bounds;for(double V:{B->X,B->Y,B->Z,B->W})Bounds.Add(MakeShared<FJsonValueNumber>(V));Frame->SetArrayField(TEXT("pewDrawBounds"),Bounds);}
        R.Frames.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(R.Directory/(R.Id+TEXT(".png")),Frame);return true;
    };
    auto Record=[&](){
        auto Sample=MakeShared<FJsonObject>();Sample->SetNumberField(TEXT("phase"),R.Phase);Sample->SetNumberField(TEXT("elapsed"),R.Elapsed);Sample->SetArrayField(TEXT("position"),XY(Position));
        Sample->SetNumberField(TEXT("acceptedGaitDistance"),PlayerGait.Distance);Sample->SetBoolField(TEXT("moving"),Moving);Sample->SetBoolField(TEXT("bodyClear"),Walkable(Position.X,Position.Y));
        if(const auto* PC=GetOwningPlayerController()){Sample->SetNumberField(TEXT("nativeProcessedX"),PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));Sample->SetNumberField(TEXT("nativeProcessedY"),PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY));}
        R.Motion.Add(MakeShared<FJsonValueObject>(Sample));++R.Samples;
    };
    if(R.Done){Neutral();return true;}
    if(!R.Begun){
        Neutral();if(FScreenshotRequest::IsScreenshotRequested())return false;
        FString Leaf;FParse::Value(FCommandLine::Get(),TEXT("MaledictionScreenshotDir="),Leaf);
        if(Leaf.IsEmpty()||Leaf.Contains(TEXT(".."))||Leaf.Contains(TEXT("/"))||Leaf.Contains(TEXT("\\"))||Leaf.Contains(TEXT(":")))Leaf=TEXT("Windows");
        R.Directory=FPaths::ProjectSavedDir()/TEXT("Screenshots")/Leaf/TEXT("Furniture-native");IFileManager::Get().MakeDirectory(*R.Directory,true);
        R.SavedArea=Area;R.SavedPosition=Position;R.SavedCamera=Camera;R.SavedGait=PlayerGait;R.SavedFlags=Flags;R.SavedCleared=Cleared;
        R.SavedHealth=Combat.Player.Health;R.SavedXP=Combat.Player.XP;R.SavedResource=Combat.Player.Resource;R.SavedDraughts=Combat.HealingDraughts;R.SavedTonics=Combat.ResourceTonics;
        R.FootstepCue=Combat.Class==ClassId::Werewolf?TEXT("footstep_heavy"):TEXT("footstep_stone");
        R.ChecksAt=SmokeChecks;R.ErrorsAt=SmokeErrors.Num();SmokeBeginCaptureBinding();R.Begun=true;
    }
    R.Elapsed+=Delta;R.MaximumDelta=FMath::Max(R.MaximumDelta,Delta);
    if(R.Case>=10){
        Neutral();if(SmokePendingCapture.IsValid()||FScreenshotRequest::IsScreenshotRequested())return false;
        SmokeCheck(R.Cases.Num()==10&&R.Frames.Num()==10,TEXT("Native furniture review covers both sides of both axes on both benches plus two actual bypasses"));
        SmokeCheck(SmokeQueuedCaptures==10&&SmokeCapturedDraws==10&&SmokeInvalidCaptures==0,TEXT("All ten actual furniture PNGs match their exact processed HUD capture metadata"));
        SmokeCheck(Combat.Player.Health==R.SavedHealth&&Combat.Player.XP==R.SavedXP&&Combat.Player.Resource==R.SavedResource
            &&Combat.HealingDraughts==R.SavedDraughts&&Combat.ResourceTonics==R.SavedTonics,TEXT("Furniture input fixtures do not change the player's earned gameplay state"));
        auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("passed"),SmokeErrors.Num()==R.ErrorsAt);Result->SetNumberField(TEXT("checks"),SmokeChecks-R.ChecksAt);
        Result->SetStringField(TEXT("scope"),TEXT("Real viewport analog input and ordinary MovePlayer ticks against measured rotated pew footprints; exact draw-bound captures. No artistic gait acceptance."));
        Result->SetArrayField(TEXT("cases"),R.Cases);Result->SetArrayField(TEXT("frames"),R.Frames);TArray<TSharedPtr<FJsonValue>> Errors;
        for(int I=R.ErrorsAt;I<SmokeErrors.Num();++I)Errors.Add(MakeShared<FJsonValueString>(SmokeErrors[I]));Result->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Result,TJsonWriterFactory<>::Create(&Json));SmokeCheck(FFileHelper::SaveStringToFile(Json,*(R.Directory/TEXT("Furniture-native.json"))),TEXT("Write native furniture evidence"));
        SmokeEndCaptureBinding();Flags=R.SavedFlags;Cleared=R.SavedCleared;Area=R.SavedArea;Position=R.SavedPosition;Camera=R.SavedCamera;PlayerGait=R.SavedGait;Moving=false;R.Done=true;return true;
    }
    if(R.Phase==0){
        Neutral();Area=2;EncounterCooldown=1000;Flags.Add(TEXT("riot"));Flags.Add(TEXT("cell_open"));
        for(const auto& E:WorldRooms()[2].Encounters)Cleared.Add(UTF8_TO_TCHAR(E.Id.c_str()));
        for(const auto& P:WorldRooms()[2].People)Cleared.Add(UTF8_TO_TCHAR(P.Id.c_str()));
        Dialogue.Empty();DialogueTime=0;Toast.Empty();ToastTime=0;AnimationIndex=-1;SetScreen(EDemoScreen::Explore);
        const int Bench=R.Case<8?R.Case/4:R.Case-8;R.PewId=Bench==0?TEXT("vigil_pew_x_1"):TEXT("vigil_pew_y_1");R.Pew=nullptr;
        for(const auto& P:WorldRooms()[2].Props)if(P.Id==TCHAR_TO_UTF8(*R.PewId))R.Pew=&P;
        SmokeCheck(R.Pew&&R.Pew->Blocking&&R.Pew->HalfExtentX>0&&R.Pew->HalfExtentY>0,TEXT("Native fixture references an actual accepted pew with measured physical floor extents"));
        if(!R.Pew){R.Case=10;return false;}
        R.Motion.Empty();R.Samples=0;R.Current=MakeShared<FJsonObject>();R.Current->SetStringField(TEXT("pewId"),R.PewId);
        R.Current->SetNumberField(TEXT("halfExtentX"),R.Pew->HalfExtentX);R.Current->SetNumberField(TEXT("halfExtentY"),R.Pew->HalfExtentY);
        if(R.Case<8){
            const int Axis=(R.Case%4)/2;const int Side=R.Case%2==0?-1:1;R.Axis=Axis==0?FVector2D(1,0):FVector2D(0,1);
            const double Extent=Axis==0?R.Pew->HalfExtentX:R.Pew->HalfExtentY,Body=Axis==0?.19:.12;
            R.Start=FVector2D(R.Pew->X,R.Pew->Y)+R.Axis*(Side*(Extent+Body+.60));R.Axis*= -Side;
            R.Id=FString::Printf(TEXT("pew%d-world%s-%s"),Bench,Axis==0?TEXT("x"):TEXT("y"),Side<0?TEXT("negative"):TEXT("positive"));
            R.Current->SetStringField(TEXT("type"),TEXT("approach-and-held-collision"));R.Current->SetNumberField(TEXT("axis"),Axis);R.Current->SetNumberField(TEXT("side"),Side);
        }else{
            R.Start=Bench==0?FVector2D(19.8,18.3):FVector2D(31.3,17.8);R.Axis=Bench==0?FVector2D(1,0):FVector2D(0,1);R.End=R.Start+R.Axis*3.4;
            R.Id=FString::Printf(TEXT("pew%d-clear-native-bypass"),Bench);R.Current->SetStringField(TEXT("type"),TEXT("ordinary-native-clear-bypass"));R.Current->SetArrayField(TEXT("expectedEnd"),XY(R.End));
            bool Clear=true;for(int I=0;I<=34;++I){const FVector2D P=R.Start+R.Axis*(I*.1);Clear&=Walkable(P.X,P.Y);}SmokeCheck(Clear,R.Id+TEXT(": complete real bypass has player-body clearance"));
        }
        R.Current->SetStringField(TEXT("id"),R.Id);R.Current->SetArrayField(TEXT("start"),XY(R.Start));Position=R.Start;Camera=Position;PlayerGait={};Moving=false;R.StartGait=0;
        R.SetupValid=Walkable(Position.X,Position.Y)&&!PropBlocksPosition(*R.Pew,Position.X,Position.Y,.19,.12);SmokeCheck(R.SetupValid,R.Id+TEXT(": native fixture starts on actual clear floor outside measured furniture"));Phase(1);return false;
    }
    Record();
    if(R.Phase==1){
        // First allow one neutral input/draw frame after fixture teleport.
        Neutral();if(R.Elapsed<.12f)return false;R.StartGait=PlayerGait.Distance;Hold(R.Axis);Phase(2);return false;
    }
    if(R.Phase==2){
        Hold(R.Axis);
        if(R.Case>=8){
            SmokeCheck(Screen==EDemoScreen::Explore&&Walkable(Position.X,Position.Y),R.Id+TEXT(": live bypass remains on body-clear exploration floor"));
            const double Along=FVector2D::DotProduct(Position-R.Start,R.Axis),Across=FVector2D::CrossProduct(Position-R.Start,R.Axis);
            if(Along<3.4&&R.Elapsed<3.5f)return false;
            SmokeCheck(Along>=3.4&&FMath::Abs(Across)<.015&&PlayerGait.Distance-R.StartGait>=3.39,R.Id+TEXT(": actual held viewport input traverses the entire bypass without drift or lost gait"));
            R.Blocked=Position;R.BlockedGait=PlayerGait.Distance;Neutral();Phase(4);return false;
        }
        if(R.Elapsed<.70f)return false;
        const auto* PC=GetOwningPlayerController();const bool Held=PC&&FMath::Abs(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX)-R.Requested.X)<.01
            &&FMath::Abs(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY)-R.Requested.Y)<.01;
        SmokeCheck(Held,R.Id+TEXT(": actual controller retains the intended native processed world-axis input"));
        const double Along=FVector2D::DotProduct(Position-R.Start,R.Axis),Across=FVector2D::CrossProduct(Position-R.Start,R.Axis);
        SmokeCheck(Along>.08&&Along<=.601&&FMath::Abs(Across)<.015&&PlayerGait.Distance-R.StartGait>.08,R.Id+TEXT(": real movement approaches the painted furniture instead of beginning artificially blocked"));
        SmokeCheck(Walkable(Position.X,Position.Y)&&!PropBlocksPosition(*R.Pew,Position.X,Position.Y,.19,.12)
            &&PropBlocksPosition(*R.Pew,Position.X+R.Axis.X*(2*R.MaximumDelta+.02),Position.Y+R.Axis.Y*(2*R.MaximumDelta+.02),.19,.12),R.Id+TEXT(": stopped body touches the measured collider within one actual movement step"));
        R.Blocked=Position;R.BlockedGait=PlayerGait.Distance;FootstepTime=0;R.FootstepAt=LastSoundTime.FindRef(FName(*R.FootstepCue));Phase(3);return false;
    }
    if(R.Phase==3){
        Hold(R.Axis);if(R.Elapsed<.45f)return false;
        SmokeCheck(Position.Equals(R.Blocked,.0001)&&!Moving&&FMath::Abs(PlayerGait.Distance-R.BlockedGait)<.00001,R.Id+TEXT(": holding against a pew accepts no additional travel and no walking-in-place gait"));
        SmokeCheck(FootstepTime==0&&LastSoundTime.FindRef(FName(*R.FootstepCue))==R.FootstepAt,R.Id+TEXT(": blocked furniture cannot emit a distance-driven player footstep"));
        if(!Capture())return false;Neutral();Phase(4);return false;
    }
    if(R.Phase==4){
        Neutral();if(R.Elapsed<.18f||SmokePendingCapture.IsValid())return false;
        if(R.Case>=8&&!R.Current->HasField(TEXT("captureQueued"))){if(!Capture())return false;R.Current->SetBoolField(TEXT("captureQueued"),true);return false;}
        R.Current->SetArrayField(TEXT("end"),XY(Position));R.Current->SetNumberField(TEXT("acceptedGaitDistance"),PlayerGait.Distance-R.StartGait);R.Current->SetNumberField(TEXT("samples"),R.Samples);R.Current->SetArrayField(TEXT("motion"),R.Motion);
        R.Cases.Add(MakeShared<FJsonValueObject>(R.Current));++R.Case;Phase(0);return false;
    }
    Neutral();SmokeCheck(false,TEXT("Unknown furniture review phase"));R.Case=10;return false;
}


