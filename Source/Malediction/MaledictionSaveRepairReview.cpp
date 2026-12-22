#include "MaledictionGame.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Slate/SceneViewport.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Input/Events.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "UnrealEngine.h"
#include <algorithm>
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

using namespace Malediction;

namespace {
struct FSaveRepairReviewState {
    int Stage=0,RewardIndex=0,CacheIndex=0,FailureCycle=0;
    float At=0;
    FString Directory,DataDirectory,DeferredCapture;
    const Encounter* Ordinary=nullptr;
    FVector2D FleeFrom,FleeForbidden;
    int FleeRoom=0;
    TArray<uint8> Baseline;
    TArray<TSharedPtr<FJsonValue>> Results,Captures;
#if PLATFORM_WINDOWS
    HANDLE Lock=INVALID_HANDLE_VALUE;
    void Unlock(){if(Lock!=INVALID_HANDLE_VALUE){CloseHandle(Lock);Lock=INVALID_HANDLE_VALUE;}}
    ~FSaveRepairReviewState(){Unlock();}
#else
    void Unlock(){}
#endif
};
}

void AMaledictionHUD::SmokeSaveRepairTick()
{
    // Only fixture setup changes state directly. Native viewport input and the
    // ordinary animation/completion ticks perform the actions under review.
    static FSaveRepairReviewState R;
    UGameViewportClient* Client=GetWorld()->GetGameViewport();
    FSceneViewport* Viewport=Client?Client->GetGameViewport():nullptr;
    const FInputDeviceId Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto Key=[&](FKey K){
        SmokeCheck(Viewport!=nullptr,TEXT("Save repair has an actual native viewport"));
        if(!Viewport)return;
        const FKeyEvent Event(K,FModifierKeysState(),Device,false,0,0);
        Viewport->OnKeyDown(Viewport->GetCachedGeometry(),Event);Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);
    };
    auto Click=[&](const FString& Id){
        const FDemoButton* B=Buttons.FindByPredicate([&](const FDemoButton& Item){return Item.Id==Id;});
        SmokeCheck(Viewport&&B&&B->Enabled,TEXT("Rendered native control is enabled: ")+Id);if(!Viewport||!B||!B->Enabled)return;
        const FIntPoint Size=Viewport->GetSizeXY();const float Scale=FMath::Min(Size.X/1280.f,Size.Y/720.f);
        const FVector2D Pixel((Size.X-1280*Scale)*.5f+(B->Pos.X+B->Size.X*.5f)*Scale,(Size.Y-720*Scale)*.5f+(B->Pos.Y+B->Size.Y*.5f)*Scale);
        const auto& G=Viewport->GetCachedGeometry();const FVector2D Local(Pixel.X/Size.X*G.GetLocalSize().X,Pixel.Y/Size.Y*G.GetLocalSize().Y);const FVector2D Absolute=G.LocalToAbsolute(Local);
        const TSet<FKey> None;Viewport->OnMouseMove(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::Invalid,0,FModifierKeysState()));
        TSet<FKey> Down;Down.Add(EKeys::LeftMouseButton);Viewport->OnMouseButtonDown(G,FPointerEvent(Device,0,Absolute,Absolute,Down,EKeys::LeftMouseButton,0,FModifierKeysState()));
        Viewport->OnMouseButtonUp(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
    };
    auto Stage=[&](int Next){R.Stage=Next;R.At=SmokeTime;};
    auto Result=[&](const FString& Id){auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("id"),Id);Item->SetNumberField(TEXT("healingDraughts"),Combat.HealingDraughts);Item->SetNumberField(TEXT("resourceTonics"),Combat.ResourceTonics);Item->SetStringField(TEXT("toast"),Toast);Item->SetStringField(TEXT("saveFailureNotice"),SaveFailureNotice);R.Results.Add(MakeShared<FJsonValueObject>(Item));return Item;};
    auto Capture=[&](const FString& Id){auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("file"),Id+TEXT(".png"));Frame->SetStringField(TEXT("id"),Id);Frame->SetStringField(TEXT("expectedSaveFailureNotice"),SaveFailureNotice);Frame->SetStringField(TEXT("toast"),Toast);R.Captures.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(R.Directory/(Id+TEXT(".png")),Frame);};
    auto Floor=[&](int RoomIndex){Area=RoomIndex;const auto& Room=WorldRooms()[RoomIndex];for(int Y=4;Y<Room.Height-4;++Y)for(int X=4;X<Room.Width-4;++X)if(Walkable(X+.5f,Y+.5f)){Position=FVector2D(X+.5,Y+.5);Camera=Position;return true;}return false;};
    auto Fixture=[&](int RoomIndex){
        SelectedClass=0;Head=0;Complexion=0;Accent=0;CharacterName=TEXT("Isolated save repair");BeginCharacter();
        Flags={TEXT("riot"),TEXT("cell_key"),TEXT("cell_open"),TEXT("weapon"),TEXT("service_key"),TEXT("armory_lever")};Cleared.Empty();Notes.Empty();
        Combat.Unarmed=false;Combat.HasRangedWeapon=false;AnimationIndex=-1;Dialogue.Empty();DialogueTime=0;Toast.Empty();ToastTime=0;SaveFailureNotice.Empty();SetScreen(EDemoScreen::Explore);EncounterCooldown=1000;
        SmokeCheck(Floor(RoomIndex),TEXT("Disposable fixture starts on real legal prison floor"));
    };
    auto Approach=[&](int RoomIndex,const char* Id){
        Area=RoomIndex;const auto& Room=WorldRooms()[RoomIndex];
        for(const auto& P:Room.Props)if(P.Id==Id)for(float Radius:{.65f,.85f,1.1f,1.4f})for(const FVector2D D:{FVector2D(0,1),FVector2D(1,0),FVector2D(0,-1),FVector2D(-1,0)}){
            const FVector2D At=FVector2D(P.X,P.Y)+D*Radius;if(!Walkable(At.X,At.Y)||!HasInteractionLine(Room,At.X,At.Y,P.X,P.Y,true))continue;
            bool Nearest=true;for(const auto& Other:Room.Props)if(Other.Id!=P.Id&&Other.AtlasCell!=0&&!Other.Hint.empty()&&FVector2D::Distance(At,FVector2D(Other.X,Other.Y))<Radius)Nearest=false;
            if(Nearest){Position=At;Camera=At;EncounterCooldown=1000;return true;}
        }return false;
    };
    auto Segment=[&](const FVector2D& From,const FVector2D& To){for(int I=1;I<=10;++I){const FVector2D P=From+(To-From)*(I/10.0);if(!Walkable(P.X,P.Y))return false;}return true;};
    auto Bytes=[&](){TArray<uint8> Out;SmokeCheck(FFileHelper::LoadFileToArray(Out,*SavePath()),TEXT("Read isolated journey bytes"));return Out;};
    auto NoTemporary=[&](){TArray<FString> Files;IFileManager::Get().FindFiles(Files,*(R.DataDirectory/TEXT("*.tmp")),true,false);return Files.IsEmpty();};
    if(R.Stage==0){
        if(SmokeTime<1)return;
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\"))||Tag.Contains(TEXT(":"))){SmokeCheck(false,TEXT("Save repair requires a safe unique review tag"));Smoke=false;FPlatformMisc::RequestExit(false);return;}
        R.Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("SaveRepairReview")/Tag);FPaths::NormalizeDirectoryName(R.Directory);
        R.DataDirectory=FPaths::ConvertRelativePathToFull(FPlatformMisc::GetEnvironmentVariable(TEXT("MALEDICTION_DATA_DIR")));FPaths::NormalizeDirectoryName(R.DataDirectory);
        const bool Isolated=R.DataDirectory==R.Directory/TEXT("Data")&&R.DataDirectory.StartsWith(TEXT("K:/"),ESearchCase::IgnoreCase);
        SmokeCheck(Isolated,TEXT("Native regression writes only its unique K: isolated Data directory"));if(!Isolated){Smoke=false;FPlatformMisc::RequestExit(false);return;}
        IFileManager::Get().MakeDirectory(*R.Directory,true);SmokeBeginCaptureBinding();Brightness=1;Subtitles=true;ReducedMotion=false;
        for(const auto& E:WorldRooms()[1].Encounters)if(E.Kinds.size()==1&&E.Kinds[0]!=EnemyKind::Boss){R.Ordinary=&E;break;}
        SmokeCheck(R.Ordinary!=nullptr,TEXT("An actual ordinary single-enemy encounter exists"));if(!R.Ordinary){Stage(99);return;}Stage(10);return;
    }
    if(SmokeTime-R.At>25&&R.Stage<90){SmokeCheck(false,FString::Printf(TEXT("Save repair stage %d completed within 25 seconds"),R.Stage));R.Unlock();Stage(99);}
    static const int Stocks[]={6,7,8,9,998,999,1000};
    if(R.Stage==10){Fixture(1);Combat.HealingDraughts=Stocks[R.RewardIndex];Combat.ResourceTonics=9;Encounter(*R.Ordinary);for(auto& E:Combat.Enemies)E.Health=1;EnemyDisplayHP={1};Stage(11);return;}
    if(R.Stage==11&&SmokeTime-R.At>.3f){Click(TEXT("attack"));Stage(12);return;}
    if(R.Stage==12&&SmokeTime-R.At>.18f){Click(TEXT("melee"));SmokeCheck(AnimationIndex>=0&&Combat.Won(),TEXT("Native attack earns victory before natural completion"));Stage(13);return;}
    if(R.Stage==13&&Screen==EDemoScreen::Explore&&AnimationIndex<0){
        const int Before=Stocks[R.RewardIndex],Expected=FMath::Min(1000,Before+1),Grant=Expected-Before;const FString Id=UTF8_TO_TCHAR(R.Ordinary->Id.c_str());
        SmokeCheck(Combat.HealingDraughts==Expected&&Combat.ResourceTonics==9&&Cleared.Contains(Id),TEXT("Real FinishBattle commits correct capped reward and clear flag"));
        SmokeCheck(Toast.Contains(FString::Printf(TEXT("+%d Healing Draught"),Grant))&&(Grant>0||Toast.Contains(TEXT("supplies full"))),TEXT("Victory toast reports actual supply gain"));
        FString AutoText;TSharedPtr<FJsonObject> Auto;const bool ParsedAuto=FFileHelper::LoadFileToString(AutoText,*SavePath())&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(AutoText),Auto)&&Auto.IsValid();
        bool AutoCleared=false;if(ParsedAuto){const TArray<TSharedPtr<FJsonValue>>* Set=nullptr;if(Auto->TryGetArrayField(TEXT("cleared"),Set))for(const auto& Value:*Set)AutoCleared|=Value->AsString()==Id;}
        SmokeCheck(ParsedAuto&&AutoCleared&&Auto->GetIntegerField(TEXT("healing_draughts"))==Expected,TEXT("Victory autosave already contains both reward and persistent clear flag"));
        auto Item=Result(FString::Printf(TEXT("victory-stock%d"),Before));Item->SetNumberField(TEXT("before"),Before);Item->SetNumberField(TEXT("expected"),Expected);Item->SetNumberField(TEXT("actualGrant"),Grant);Item->SetStringField(TEXT("clearFlag"),Id);Item->SetNumberField(TEXT("xpReward"),Combat.LastXPReward);
        const FString VictoryToast=Toast;SmokeCheck(Save(true,TEXT("malediction-smoke-reward-roundtrip.json")),TEXT("Write isolated reward roundtrip"));Combat.HealingDraughts=0;Cleared.Remove(Id);
        SmokeCheck(Load(TEXT("malediction-smoke-reward-roundtrip.json"))&&Combat.HealingDraughts==Expected&&Cleared.Contains(Id),TEXT("Reward count and clear flag survive native save/load"));
        Encounter(*R.Ordinary);SmokeCheck(Screen==EDemoScreen::Explore&&Combat.HealingDraughts==Expected,TEXT("Cleared encounter cannot duplicate its victory reward"));EncounterCooldown=1000;Toast=VictoryToast;ToastTime=7;R.DeferredCapture=Item->GetStringField(TEXT("id"));Stage(14);return;
    }
    if(R.Stage==14&&SmokeTime-R.At>.3f&&!SmokePendingCapture.IsValid()){if(!R.DeferredCapture.IsEmpty()){Capture(R.DeferredCapture);R.DeferredCapture.Empty();return;}if(++R.RewardIndex<UE_ARRAY_COUNT(Stocks))Stage(10);else Stage(20);return;}
    if(R.Stage==20){Fixture(3);Combat.HealingDraughts=Combat.ResourceTonics=R.CacheIndex?1000:999;SmokeCheck(Approach(3,"armory_chest"),TEXT("Stand on actual floor beside armory cache"));Stage(21);return;}
    if(R.Stage==21&&SmokeTime-R.At>.25f){Key(EKeys::E);const int Gain=R.CacheIndex?0:1;
        SmokeCheck(Combat.HealingDraughts==1000&&Combat.ResourceTonics==1000&&Flags.Contains(TEXT("armory_chest")),TEXT("Native cache interaction grants secondary equipment while respecting capacity"));
        SmokeCheck(Toast.Contains(FString::Printf(TEXT("+%d draughts, +%d tonic"),Gain,Gain)),TEXT("Cache toast reports exact actual grants"));auto Item=Result(FString::Printf(TEXT("cache-stock%d"),R.CacheIndex?1000:999));Item->SetNumberField(TEXT("actualGrant"),Gain);Capture(Item->GetStringField(TEXT("id")));Stage(22);return;}
    if(R.Stage==22&&!SmokePendingCapture.IsValid()){Key(EKeys::E);SmokeCheck(Combat.HealingDraughts==1000&&Combat.ResourceTonics==1000&&Dialogue.Contains(TEXT("empty")),TEXT("Repeated cache interaction never grants duplicate supplies"));if(++R.CacheIndex<2)Stage(20);else Stage(30);return;}
    if(R.Stage==30){Fixture(4);Combat.HealingDraughts=1000;SmokeCheck(Approach(4,"gallery_key"),TEXT("Stand on actual floor beside surgeon note"));Stage(31);return;}
    if(R.Stage==31&&SmokeTime-R.At>.25f){Key(EKeys::E);SmokeCheck(Combat.HealingDraughts==1000&&Flags.Contains(TEXT("gallery_key"))&&Notes.Contains(TEXT("surgeon")),TEXT("Native note interaction acquires key and note at supply capacity"));SmokeCheck(Toast.Contains(TEXT("+0 Healing Draught"))&&Toast.Contains(TEXT("supplies full")),TEXT("Surgeon toast avoids false reward at capacity"));auto Item=Result(TEXT("surgeon-capacity"));Capture(Item->GetStringField(TEXT("id")));Stage(32);return;}
    if(R.Stage==32&&!SmokePendingCapture.IsValid()){Key(EKeys::E);SmokeCheck(Combat.HealingDraughts==1000&&Dialogue.Contains(TEXT("already taken")),TEXT("Repeated surgeon note does not claim another key or draught"));Stage(40);return;}
    if(R.Stage==40){Fixture(1);Combat.HealingDraughts=42+R.FailureCycle*2;Combat.ResourceTonics=11;SmokeCheck(Save(true),TEXT("Write valid isolated baseline before forced replacement failure"));R.Baseline=Bytes();FFileHelper::SaveArrayToFile(R.Baseline,*(R.Directory/FString::Printf(TEXT("failure%d-baseline.bin"),R.FailureCycle)));
#if PLATFORM_WINDOWS
        R.Lock=CreateFileW(*SavePath(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);SmokeCheck(R.Lock!=INVALID_HANDLE_VALUE,TEXT("Hold isolated journey without FILE_SHARE_DELETE"));
#else
        SmokeCheck(false,TEXT("Native replacement lock fixture requires Windows"));
#endif
        --Combat.Player.Health;++Combat.HealingDraughts;Flags.Add(TEXT("save_repair_latest"));const bool Saved=Save(true);
        SmokeCheck(!Saved&&Bytes()==R.Baseline&&NoTemporary(),TEXT("Failed quiet atomic replacement keeps previous bytes and removes its temporary sibling"));SmokeCheck(!SaveFailureNotice.IsEmpty()&&Toast==SaveFailureNotice,TEXT("Quiet failure creates immediate and persistent journey warning"));
        Notify(TEXT("An ordinary reward toast must not hide the save warning."),7);Stage(41);return;
    }
    if(R.Stage==41&&SmokeTime-R.At>.25f){SmokeCheck(!SaveFailureNotice.IsEmpty()&&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("retry_save")&&B.Enabled;}),TEXT("Explore retains rendered save warning and native Retry control after another toast"));Capture(FString::Printf(TEXT("failure%d-explore"),R.FailureCycle));Stage(42);return;}
    if(R.Stage==42&&!SmokePendingCapture.IsValid()){Key(EKeys::Escape);Stage(43);return;}
    if(R.Stage==43&&SmokeTime-R.At>.25f){SmokeCheck(Screen==EDemoScreen::Pause&&!SaveFailureNotice.IsEmpty()&&Buttons.ContainsByPredicate([](const FDemoButton& B){return B.Id==TEXT("retry_save")&&B.Enabled;}),TEXT("Persistent textured save warning survives native pause transition"));Key(EKeys::F5);SmokeCheck(!SaveFailureNotice.IsEmpty()&&Bytes()==R.Baseline&&NoTemporary(),TEXT("Native F5 under lock preserves the previous journey and warning"));Capture(FString::Printf(TEXT("failure%d-pause"),R.FailureCycle));Stage(44);return;}
    if(R.Stage==44&&!SmokePendingCapture.IsValid()){R.Unlock();if(R.FailureCycle==0)Click(TEXT("retry_save"));else Key(EKeys::F5);SmokeCheck(SaveFailureNotice.IsEmpty()&&Bytes()!=R.Baseline&&NoTemporary(),TEXT("Native retry succeeds after lock release and clears the persistent warning"));
        const int Expected=43+R.FailureCycle*2,Health=Combat.Player.Health;Combat.HealingDraughts=0;Flags.Remove(TEXT("save_repair_latest"));Key(EKeys::F9);SmokeCheck(Screen==EDemoScreen::Explore&&Combat.HealingDraughts==Expected&&Combat.Player.Health==Health&&Flags.Contains(TEXT("save_repair_latest")),TEXT("Native load restores latest successful retry state"));EncounterCooldown=1000;auto Item=Result(FString::Printf(TEXT("failure%d-recovered"),R.FailureCycle));Item->SetStringField(TEXT("retryInput"),R.FailureCycle?TEXT("F5"):TEXT("native Retry save button"));R.DeferredCapture=Item->GetStringField(TEXT("id"));Stage(45);return;}
    if(R.Stage==45&&SmokeTime-R.At>.3f&&!SmokePendingCapture.IsValid()){if(!R.DeferredCapture.IsEmpty()){Capture(R.DeferredCapture);R.DeferredCapture.Empty();return;}if(++R.FailureCycle<2)Stage(40);else Stage(50);return;}
    if(R.Stage==50){Fixture(1);bool Found=false;for(int RoomIndex=1;RoomIndex<5&&!Found;++RoomIndex){Area=RoomIndex;const auto& Room=WorldRooms()[RoomIndex];for(int Y=20;Y<(Room.Height-2)*10&&!Found;++Y)for(int X=20;X<(Room.Width-2)*10&&!Found;++X){const FVector2D P(X/10.0,Y/10.0),Bad=P+FVector2D(-1.5,0);if(Walkable(P.X,P.Y)&&Walkable(Bad.X,Bad.Y)&&!Segment(P,Bad)&&Segment(P,P+FVector2D(1.5,0))){R.FleeFrom=P;R.FleeForbidden=Bad;R.FleeRoom=RoomIndex;Found=true;}}}
        SmokeCheck(Found,TEXT("Measured real-map retreat fixture has a clear left endpoint across a blocked intermediate segment"));if(!Found){Stage(99);return;}Area=R.FleeRoom;Position=R.FleeFrom;Camera=Position;EncounterCooldown=1000;
        Malediction::Encounter E;E.Id="save_repair_flee";E.Title="Measured retreat path";E.X=Position.X;E.Y=Position.Y;E.Kinds={EnemyKind::Guard};Encounter(E);Stage(51);return;}
    if(R.Stage==51&&SmokeTime-R.At>.3f){Click(TEXT("flee"));SmokeCheck(Combat.Fled()&&AnimationIndex>=0,TEXT("Native Flee starts its ordinary animation and escape result"));Stage(52);return;}
    if(R.Stage==52&&Screen==EDemoScreen::Explore&&AnimationIndex<0){SmokeCheck(FVector2D::Distance(Position,R.FleeForbidden)>.1f&&FMath::Abs(FVector2D::Distance(Position,R.FleeFrom)-1.5)<.01f&&Segment(R.FleeFrom,Position),TEXT("Real flee completion follows a clear segment and never teleports across the blocking obstacle"));SmokeCheck(!Cleared.Contains(TEXT("save_repair_flee"))&&EncounterCooldown>=4.99f&&EncounterCooldown<=5.f,TEXT("Flee leaves the encounter uncleared and starts five seconds of proximity grace"));auto Item=Result(TEXT("flee-intermediate-obstacle"));Item->SetNumberField(TEXT("room"),R.FleeRoom);Item->SetNumberField(TEXT("fromX"),R.FleeFrom.X);Item->SetNumberField(TEXT("fromY"),R.FleeFrom.Y);Item->SetNumberField(TEXT("forbiddenX"),R.FleeForbidden.X);Item->SetNumberField(TEXT("forbiddenY"),R.FleeForbidden.Y);Item->SetNumberField(TEXT("actualX"),Position.X);Item->SetNumberField(TEXT("actualY"),Position.Y);Item->SetNumberField(TEXT("graceSeconds"),EncounterCooldown);R.DeferredCapture=Item->GetStringField(TEXT("id"));Stage(98);return;}
    if(R.Stage==98&&SmokeTime-R.At>.3f){Capture(R.DeferredCapture);R.DeferredCapture.Empty();Stage(99);return;}
    if(R.Stage==99&&!SmokePendingCapture.IsValid()){
        R.Unlock();SmokeCheck(SmokeQueuedCaptures==SmokeCapturedDraws&&SmokeInvalidCaptures==0,TEXT("Every focused regression PNG has its exact native captured-draw binding"));auto Report=MakeShared<FJsonObject>();Report->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Report->SetStringField(TEXT("reviewType"),TEXT("combat-save-repairs"));Report->SetStringField(TEXT("scope"),TEXT("Actual native input, natural battle completion, capped supply interactions, isolated atomic failure/retry and measured retreat path. Captures require direct UI inspection; this does not accept general animation or audio quality."));Report->SetStringField(TEXT("dataDirectory"),R.DataDirectory);Report->SetNumberField(TEXT("checks"),SmokeChecks);Report->SetNumberField(TEXT("renderWidth"),Viewport?Viewport->GetSizeXY().X:0);Report->SetNumberField(TEXT("renderHeight"),Viewport?Viewport->GetSizeXY().Y:0);Report->SetArrayField(TEXT("cases"),R.Results);Report->SetArrayField(TEXT("captures"),R.Captures);TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& E:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(E));Report->SetArrayField(TEXT("errors"),Errors);FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(R.Directory/TEXT("Save-repair-review.json")));SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);
    }
}
