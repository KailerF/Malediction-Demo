#include "MaledictionGame.h"
#include "WorldEngagement.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Slate/SceneViewport.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Input/Events.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include <algorithm>

using namespace Malediction;
namespace {
FString PT(const std::string& text){return UTF8_TO_TCHAR(text.c_str());}
const char* SentryId="npc_cellblock_card_table_sentry";
const char* SergeantId="npc_cellblock_riot_sergeant";
}

// Explicit diagnostic mode only. Exercises the real HUD/planner/model/save
// bridges with bounded synchronous presentation queues, NOT a temporal art test.
void AMaledictionHUD::SmokeProximityReviewTick()
{
    struct FReview {
        int Phase=0,Sub=0;float Wait=0;double Start=0;FString Root,File,Data;
        FString Dead,Survivor;WorldEngagementPlan Retry;
        FVector2D SavedPosition;int SavedHP=0;TArray<uint8> Original;
        TArray<TSharedPtr<FJsonValue>> Records,Captures;
    };
    static FReview Review;
    auto Require=[&](bool Result,const TCHAR* Label){SmokeCheck(Result,Label);if(!Result)Review.Phase=99;return Result;};
    UGameViewportClient* Client=GetWorld()->GetGameViewport();FSceneViewport* Viewport=Client?Client->GetGameViewport():nullptr;
    const FInputDeviceId Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto Key=[&](FKey K) {
        if(!Require(Viewport!=nullptr,TEXT("Proximity diagnostics use the actual native viewport")))return;
        const FKeyEvent Event(K,FModifierKeysState(),Device,false,0,0);
        Viewport->OnKeyDown(Viewport->GetCachedGeometry(),Event);Viewport->OnKeyUp(Viewport->GetCachedGeometry(),Event);
    };
    auto Click=[&](const FString& Id) {
        const FDemoButton* B=Buttons.FindByPredicate([&](const FDemoButton& Item){return Item.Id==Id;});
        if(!Require(Viewport&&B&&B->Enabled,TEXT("Actual enabled rendered control exists for native click")))return;
        const FIntPoint Size=Viewport->GetSizeXY();const float Scale=FMath::Min(Size.X/1280.f,Size.Y/720.f);
        const FVector2D Pixel((Size.X-1280*Scale)*.5f+(B->Pos.X+B->Size.X*.5)*Scale,(Size.Y-720*Scale)*.5f+(B->Pos.Y+B->Size.Y*.5)*Scale);
        const auto& G=Viewport->GetCachedGeometry();const FVector2D Local(Pixel.X/Size.X*G.GetLocalSize().X,Pixel.Y/Size.Y*G.GetLocalSize().Y);const FVector2D Absolute=G.LocalToAbsolute(Local);
        const TSet<FKey> None;Viewport->OnMouseMove(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::Invalid,0,FModifierKeysState()));
        TSet<FKey> Down;Down.Add(EKeys::LeftMouseButton);Viewport->OnMouseButtonDown(G,FPointerEvent(Device,0,Absolute,Absolute,Down,EKeys::LeftMouseButton,0,FModifierKeysState()));
        Viewport->OnMouseButtonUp(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
    };
    auto Entry=[&](const char* Id)->const Malediction::Encounter* {
        for(const auto& E:WorldRooms()[0].Encounters)if(E.Id==Id)return &E;return nullptr;
    };
    auto Shot=[&](const TCHAR* Name) {
        auto Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("file"),Name);Frame->SetStringField(TEXT("scope"),TEXT("Bound still; manual inspection required, not temporal art acceptance."));
        Review.Captures.Add(MakeShared<FJsonValueObject>(Frame));SmokeQueueCapture(Review.Root/Name,Frame);
    };
    auto Record=[&](const TCHAR* Name,bool Controlled=false) {
        auto Object=MakeShared<FJsonObject>();Object->SetStringField(TEXT("case"),Name);Object->SetBoolField(TEXT("controlled_positions"),Controlled);
        Object->SetNumberField(TEXT("world_time"),Time);Object->SetNumberField(TEXT("screen"),static_cast<int>(Screen));
        Object->SetStringField(TEXT("active_encounter"),ActiveEncounter);Object->SetNumberField(TEXT("cooldown"),EncounterCooldown);
        TArray<TSharedPtr<FJsonValue>> Members;
        for(size_t I=0;I<ActiveWorldEngagement.Members.size();++I) {
            const auto& M=ActiveWorldEngagement.Members[I];auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("person_id"),PT(M.PersonId));Row->SetStringField(TEXT("encounter_id"),PT(M.EncounterId));
            Row->SetStringField(TEXT("name"),PT(M.Name));Row->SetNumberField(TEXT("x"),M.X);Row->SetNumberField(TEXT("y"),M.Y);
            Row->SetNumberField(TEXT("starting_health"),M.StartingHealth);
            if(I<Combat.Enemies.size())Row->SetNumberField(TEXT("health"),Combat.Enemies[I].Health);
            Row->SetBoolField(TEXT("cleared"),Cleared.Contains(PT(M.PersonId)));Members.Add(MakeShared<FJsonValueObject>(Row));
        }
        Object->SetArrayField(TEXT("members"),Members);
        TArray<TSharedPtr<FJsonValue>> Memory;
        for(const auto& M:WorldEnemyMemory) {
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),PT(M.Id));Row->SetNumberField(TEXT("health"),M.Health);
            Row->SetNumberField(TEXT("max_health"),M.MaxHealth);Row->SetNumberField(TEXT("x"),M.X);Row->SetNumberField(TEXT("y"),M.Y);Memory.Add(MakeShared<FJsonValueObject>(Row));
        }
        Object->SetArrayField(TEXT("survivor_memory"),Memory);Review.Records.Add(MakeShared<FJsonValueObject>(Object));
    };
    auto PlaceNear=[&](const std::string& Leader,bool NeedBoth)->bool {
        const auto& Room=WorldRooms()[0];const Person* Person=nullptr;
        for(const auto& P:Room.People)if(P.Id==Leader)Person=&P;
        if(!Person)return false;const auto A=WorldPersonMotion(Room,*Person);
        for(int DX=-12;DX<=12;++DX)for(int DY=-12;DY<=12;++DY) {
            const FVector2D At(A.X+DX*.1f,A.Y+DY*.1f);const float Distance=static_cast<float>(FVector2D::Distance(At,FVector2D(A.X,A.Y)));
            if(Distance<.5f||Distance>1.3f||!Walkable(At.X,At.Y)
                ||!HasInteractionLine(Room,At.X,At.Y,A.X,A.Y,true))continue;
            Position=At;Camera=At;PlayerGait={};
            if(NeedBoth) {
                const auto* E=Entry(SentryId);if(!E)return false;
                const auto Plan=PlanWorldEngagement(Room,*E,WorldEngagementSnapshots(Room),At.X,At.Y,true);
                if(Plan.Members.size()!=2)continue;
                const auto& Other=Plan.Members[1];
                if(FVector2D::Distance(At,FVector2D(Other.X,Other.Y))<Distance+.2f)continue;
            }
            return true;
        }
        return false;
    };
    auto PrepareNatural=[&](bool Wounded=false,bool LowPlayer=false)->bool {
        Combat=CombatModel(1337);Combat.SetClass(ClassId::Vampire,"Proximity fixture");SelectedClass=0;Head=0;Complexion=0;Accent=0;
        CharacterName=TEXT("Proximity fixture");HasCharacter=true;Area=0;Time=4;AnimationIndex=-1;AnimationTime=0;
        Flags={TEXT("riot"),TEXT("cell_key"),TEXT("cell_open"),TEXT("opening_guards_dead")};Cleared.Empty();Notes.Empty();
        for(const auto& R:WorldRooms())for(const auto& E:R.Encounters)Cleared.Add(PT(E.Id));
        Cleared.Remove(UTF8_TO_TCHAR(SentryId));Cleared.Remove(UTF8_TO_TCHAR(SergeantId));
        WorldEnemyMemory.clear();ActiveWorldEngagement={};DialogueTime=ToastTime=0;EncounterCooldown=100;SetScreen(EDemoScreen::Explore);
        if(!Entry(SentryId)||!Entry(SergeantId))return false;
        if(Wounded)for(const auto& P:WorldRooms()[0].People)if(P.Id==SentryId) {
            const auto At=WorldPersonMotion(WorldRooms()[0],P);CombatModel Template;Template.BeginBattle({P.Kind});const int Max=Template.Enemies[0].MaxHealth;
            WorldEnemyMemory.push_back({P.Id,At.X,At.Y,(Max+1)/2,Max});
        }
        if(LowPlayer)Combat.Player.Health=1;
        DisplayHP=Combat.Player.Health;DisplayResource=Combat.Player.Resource;
        return PlaceNear(SentryId,true);
    };
    auto NaturalRoster=[&]()->bool {
        return Combat.Enemies.size()==2&&ActiveWorldEngagement.Members.size()==2
            &&ActiveWorldEngagement.Members[0].PersonId==SentryId&&ActiveWorldEngagement.Members[1].PersonId==SergeantId
            &&Combat.Enemies[0].Kind==EnemyKind::Guard&&Combat.Enemies[1].Kind==EnemyKind::Guard;
    };
    if(Review.Start==0) {
        Review.Start=FPlatformTime::Seconds();FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty()||Tag.Contains(TEXT(".."))||Tag.Contains(TEXT("/"))||Tag.Contains(TEXT("\\"))||Tag.Contains(TEXT(":"))) {SmokeCheck(false,TEXT("Proximity diagnostics require a safe explicit review tag"));Smoke=false;FPlatformMisc::RequestExit(false);return;}
        Review.Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ProximityReview")/Tag);FPaths::NormalizeDirectoryName(Review.Root);
        if(!Review.Root.StartsWith(TEXT("K:"),ESearchCase::IgnoreCase)){SmokeCheck(false,TEXT("Proximity diagnostics output must remain on K:"));Smoke=false;FPlatformMisc::RequestExit(false);return;}
        Review.Data=FPaths::ConvertRelativePathToFull(FPlatformMisc::GetEnvironmentVariable(TEXT("MALEDICTION_DATA_DIR")));FPaths::NormalizeDirectoryName(Review.Data);
        if(!Require(Review.Data==Review.Root/TEXT("Data")&&Review.Data.StartsWith(TEXT("K:/"),ESearchCase::IgnoreCase),TEXT("Explicit native data boundary equals this unique review directory/Data before any fixture save"))) {Smoke=false;FPlatformMisc::RequestExit(false);return;}
        IFileManager::Get().MakeDirectory(*Review.Root,true);SmokeBeginCaptureBinding();Review.File=TEXT("malediction-smoke-save.json");
    }
    if(FPlatformTime::Seconds()-Review.Start>90&&Review.Phase!=99){SmokeCheck(false,TEXT("Proximity diagnostics exceeded bounded90seconds"));Review.Phase=99;}
    if(Review.Phase==99||Review.Phase==9) {
        if(Review.Phase==9&&SmokeCapturedDraws<SmokeQueuedCaptures&&FPlatformTime::Seconds()-Review.Start<90)return;
        Require(SmokeQueuedCaptures==SmokeCapturedDraws&&SmokeInvalidCaptures==0,TEXT("Every proximity still has its exact processed native captured-draw binding"));
        auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Result->SetNumberField(TEXT("checks"),SmokeChecks);
        Result->SetStringField(TEXT("scope"),TEXT("Native viewport F/F5/F9/retry, naturally ticked stationary auto engagement and real settlement/save bridges; current natural guard pair and explicitly controlled mixed-faction case. Model attacks resolve presentation synchronously and are labelled direct-model bridges. No temporal art or human-playtest acceptance."));
        Result->SetStringField(TEXT("reviewType"),TEXT("proximity-groups"));Result->SetStringField(TEXT("dataDirectory"),Review.Data);
        Result->SetNumberField(TEXT("renderWidth"),Viewport?Viewport->GetSizeXY().X:0);Result->SetNumberField(TEXT("renderHeight"),Viewport?Viewport->GetSizeXY().Y:0);
        Result->SetArrayField(TEXT("cases"),Review.Records);Result->SetArrayField(TEXT("captures"),Review.Captures);TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Result->SetArrayField(TEXT("errors"),Errors);
        FString Json;FJsonSerializer::Serialize(Result,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(Review.Root/TEXT("Proximity-review.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp,Display,TEXT("MALEDICTION PROXIMITY REVIEW COMPLETE: %d checks, %d failures; %s"),SmokeChecks,SmokeErrors.Num(),*Review.Root);
        SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
    }
    if(SmokeTime<2||SmokeTime<Review.Wait)return;
    switch(Review.Phase) {
    case 0:
        if(Review.Sub==0) {
            if(!Require(PrepareNatural(),TEXT("Real Sentry/Sergeant convergence has a reachable shared-LOS approach")))return;
            Key(EKeys::F);Review.Sub=1;Review.Wait=SmokeTime+.2f;return;
        }
        if(!Require(Screen==EDemoScreen::Combat&&NaturalRoster(),TEXT("Native viewport F recruits exactly current Sentry+Sergeant guards after ordinary ticks")))return;
        Review.Sub=0;Record(TEXT("natural-two-guards-native-F"));Shot(TEXT("01-natural-guard-group.png"));break;
    case 1:
        Review.Dead=PT(ActiveWorldEngagement.Members[0].PersonId);Review.Survivor=PT(ActiveWorldEngagement.Members[1].PersonId);
        Combat.Enemies[0].Health=1;Combat.Enemies[1].Health=17;Combat.Enemies[1].Stunned=5;Target=0;Act(ActionId::Bite);AnimationIndex=-1;
        if(!Require(Combat.Enemies[0].Health==0&&Combat.Enemies[1].Health==17&&!Cleared.Contains(Review.Dead),TEXT("Actual one-target action kills only slot0 before any world commit")))return;
        Act(ActionId::Flee);AnimationIndex=-1;if(!Require(Combat.Fled(),TEXT("Actual model Flee resolves an ordinary named group")))return;FinishBattle();
        if(!Require(Screen==EDemoScreen::Explore&&Cleared.Contains(Review.Dead)&&!Cleared.Contains(Review.Survivor)
            &&WorldEnemyMemory.size()==1&&WorldEnemyMemory[0].Health==17&&EncounterCooldown==5,TEXT("Retreat commits only actual dead ID, exact wounded survivor and flee grace")))return;
        Record(TEXT("direct-model-bridge-retreat-one-dead-one-wounded"));Shot(TEXT("02-retreat-world.png"));break;
    case 2: {
        if(Review.Sub==0) {
            Review.SavedPosition=Position;Key(EKeys::F5);Review.Sub=1;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==1) {
            if(!Require(FFileHelper::LoadFileToArray(Review.Original,*SavePath())&&Review.Original.Num()>0,TEXT("Native viewport F5 wrote the isolated primary journey")))return;
            WorldEnemyMemory.clear();Cleared.Remove(Review.Dead);Combat.Player.Health=1;
            Key(EKeys::F9);Review.Sub=2;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==2) {
            if(!Require(Screen==EDemoScreen::Explore&&Cleared.Contains(Review.Dead)&&!Cleared.Contains(Review.Survivor)&&WorldEnemyMemory.size()==1
                &&WorldEnemyMemory[0].Health==17&&Position.Equals(Review.SavedPosition,.0001),TEXT("Native viewport F9 restores exact survivor HP, retreat position and individual death after ordinary ticks")))return;
            TArray<uint8> After;FFileHelper::LoadFileToArray(After,*SavePath());Require(After==Review.Original,TEXT("Successful native F9 leaves original primary save bytes unchanged"));
            FString Text;FFileHelper::LoadFileToString(Text,*SavePath());TSharedPtr<FJsonObject> Document;
            if(!Require(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Document)&&Document.IsValid(),TEXT("Isolated primary fixture document is readable")))return;
            const auto& Rows=Document->GetArrayField(TEXT("world_enemy_memory"));if(!Require(Rows.Num()==1,TEXT("Retreat document represents exactly one survivor")))return;
            Rows[0]->AsObject()->SetStringField(TEXT("id"),TEXT("unknown_hostile"));FString Bad;FJsonSerializer::Serialize(Document.ToSharedRef(),TJsonWriterFactory<>::Create(&Bad));
            if(!Require(FFileHelper::SaveStringToFile(Bad,*SavePath(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),TEXT("Malformed fixture writes only isolated primary data")))return;
            Review.SavedHP=Combat.Player.Health;Key(EKeys::F9);Review.Sub=3;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==3) {
            if(!Require(Combat.Player.Health==Review.SavedHP&&Position.Equals(Review.SavedPosition,.0001)&&WorldEnemyMemory.size()==1
                &&WorldEnemyMemory[0].Health==17&&Cleared.Contains(Review.Dead)&&Toast.Contains(TEXT("could not be loaded")),TEXT("Malformed primary native F9 rejects atomically without mutating the journey")))return;
            if(!Require(FFileHelper::SaveArrayToFile(Review.Original,*SavePath()),TEXT("Restore exact original bytes inside disposable isolated data")))return;
            Key(EKeys::F9);Review.Sub=4;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==4) {
            if(!Require(EncounterCooldown>0&&EncounterCooldown<=2&&Screen==EDemoScreen::Explore,TEXT("Actual native F9 restores its positive arrival grace")))return;
            if(!Require(PlaceNear(TCHAR_TO_UTF8(*Review.Survivor),false),TEXT("Actual wounded survivor has a reachable stationary approach")))return;
            Review.Sub=5;Review.Wait=SmokeTime+.15f;return;
        }
        if(Review.Sub==5) {
            if(!Require(Screen==EDemoScreen::Explore&&EncounterCooldown>0,TEXT("Normal exploration ticks respect actual load grace beside the living survivor")))return;
            EncounterCooldown=0;Review.Sub=6;Review.Wait=SmokeTime+.2f;return;
        }
        if(!Require(Screen==EDemoScreen::Combat&&ActiveWorldEngagement.Members.size()==1&&PT(ActiveWorldEngagement.Members[0].PersonId)==Review.Survivor&&Combat.Enemies[0].Health==17,
            TEXT("Normal stationary exploration ticks auto-engage exact survivor ID/HP without resurrecting leader")))return;
        Review.Sub=0;Record(TEXT("native-F5-F9-and-naturally-ticked-survivor-reengagement"));Shot(TEXT("03-survivor-reengagement.png"));break;
    }
    case 3:
        if(Review.Sub==0) {
            if(!Require(PrepareNatural(true,true),TEXT("Wounded guard retry fixture uses genuine current post positions")))return;
            Key(EKeys::F);Review.Sub=1;Review.Wait=SmokeTime+.2f;return;
        }
        if(!Require(NaturalRoster(),TEXT("Native F retry fixture captures the exact natural two-guard roster")))return;
        Review.Retry=ActiveWorldEngagement;Act(ActionId::Defend);AnimationIndex=-1;
        if(!Require(Combat.Status()==BattleStatus::Defeat,TEXT("Direct model bridge: actual defended enemy response defeats one-HP player")))return;FinishBattle();
        Require(Screen==EDemoScreen::Defeat&&!Cleared.Contains(UTF8_TO_TCHAR(SentryId))&&!Cleared.Contains(UTF8_TO_TCHAR(SergeantId)),TEXT("Defeat commits no represented enemy clear IDs"));
        Review.Sub=0;Record(TEXT("direct-model-defeat-preserves-world-checkpoint"));Shot(TEXT("04-group-defeat.png"));break;
    case 4:
        if(Review.Sub==0) {Time+=10;Click(TEXT("retry"));Review.Sub=1;Review.Wait=SmokeTime+.2f;return;}
        if(!Require(Screen==EDemoScreen::Combat&&NaturalRoster(),TEXT("Native rendered Retry click reuses exact captured group despite later patrol time")))return;
        for(size_t I=0;I<Review.Retry.Members.size();++I)Require(Combat.Enemies[I].Health==Review.Retry.Members[I].StartingHealth
            &&ActiveWorldEngagement.Members[I].X==Review.Retry.Members[I].X&&ActiveWorldEngagement.Members[I].Y==Review.Retry.Members[I].Y,TEXT("Retry preserves each original wound and actor position"));
        Review.Sub=0;Record(TEXT("native-retry-frozen-roster-and-wounds"));Shot(TEXT("05-group-retry.png"));break;
    case 5: {
        if(!Require(PrepareNatural(),TEXT("Mixed-faction controlled fixture resets safely")))return;
        const auto& Room=WorldRooms()[0];const Person* Prisoner=nullptr;
        for(const auto& P:Room.People)if(P.Kind==EnemyKind::Prisoner&&P.Hostile&&!IsOccupiedCellInterior(static_cast<int>(P.X),static_cast<int>(P.Y))) {Prisoner=&P;break;}
        if(!Require(Prisoner!=nullptr,TEXT("Controlled mixed fixture uses an actual free hostile prisoner identity")))return;
        const auto Snapshots=WorldEngagementSnapshots(Room);const WorldEnemySnapshot* Guard=nullptr;for(const auto& S:Snapshots)if(S.Id==SentryId)Guard=&S;
        if(!Require(Guard!=nullptr,TEXT("Mixed fixture guard sample exists")))return;
        CombatModel Template;Template.BeginBattle({Prisoner->Kind});bool Placed=false;
        for(float DX:{.8f,-.8f,1.1f,-1.1f})for(float DY:{0.f,.5f,-.5f})if(!Placed&&WorldEnemyPositionValid(Room,Guard->X+DX,Guard->Y+DY,true)
            &&HasInteractionLine(Room,Position.X,Position.Y,Guard->X+DX,Guard->Y+DY,true)) {
            WorldEnemyMemory.push_back({Prisoner->Id,Guard->X+DX,Guard->Y+DY,Template.Enemies[0].MaxHealth,Template.Enemies[0].MaxHealth});Placed=true;
        }
        if(!Require(Placed&&ValidateWorldEnemyMemory(WorldEnemyMemory,WorldRooms(),true,true),TEXT("Controlled nearby prisoner occupies genuine clear floor with valid memory")))return;
        Cleared.Remove(PT(Prisoner->Id));Encounter(*Entry(SentryId));
        Require(NaturalRoster(),TEXT("Nearby opposing prisoner never joins the two actual guards"));
        for(const auto& M:ActiveWorldEngagement.Members)Require(M.PersonId!=Prisoner->Id,TEXT("Mixed faction persistent slot mapping excludes the prisoner"));
        Record(TEXT("controlled-mixed-faction-exclusion"),true);Shot(TEXT("06-mixed-faction-guard-group.png"));break;
    }
    case 6:
        if(!Require(PrepareNatural(),TEXT("Locked threshold fixture resets safely")))return;
        SetScreen(EDemoScreen::Explore);EncounterCooldown=100;
        for(int Y=0;Y<WorldRooms()[0].Height;++Y)for(int X=0;X<WorldRooms()[0].Width;++X)if(IsOpeningCellDoorway(X,Y))
            Require(TileAt(WorldRooms()[0],X,Y)==Tile::Bars&&!Walkable(X+.5f,Y+.5f),TEXT("Actual occupied-cell bar remains movement-blocking after player gate opens"));
        Record(TEXT("six-real-locked-cell-thresholds"));Shot(TEXT("07-locked-thresholds.png"));break;
    case 7:
        if(Review.Sub==0) {
            if(!Require(PrepareNatural(),TEXT("Full victory fixture uses the natural guard pair")))return;
            Key(EKeys::F);Review.Sub=1;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==1) {
            if(!Require(NaturalRoster(),TEXT("Native F victory fixture begins with correct two represented guards")))return;
            for(auto& Enemy:Combat.Enemies){Enemy.Health=1;Enemy.Stunned=8;}
            Target=0;Act(ActionId::Bite);AnimationIndex=-1;Target=1;Act(ActionId::Bite);AnimationIndex=-1;
            if(!Require(Combat.Won(),TEXT("Direct model bridge: two real one-action attacks defeat both represented guards")))return;FinishBattle();
            Require(Screen==EDemoScreen::Explore&&Cleared.Contains(UTF8_TO_TCHAR(SentryId))&&Cleared.Contains(UTF8_TO_TCHAR(SergeantId))&&WorldEnemyMemory.empty(),TEXT("Victory clears both exact identities and removes only their memories"));
            Key(EKeys::F5);Review.Sub=2;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==2) {
            Cleared.Remove(UTF8_TO_TCHAR(SentryId));Cleared.Remove(UTF8_TO_TCHAR(SergeantId));
            Key(EKeys::F9);Review.Sub=3;Review.Wait=SmokeTime+.2f;return;
        }
        if(Review.Sub==3) {
            if(!Require(Cleared.Contains(UTF8_TO_TCHAR(SentryId))&&Cleared.Contains(UTF8_TO_TCHAR(SergeantId)),TEXT("Native F9 restores both exact victorious clear identities")))return;
            Key(EKeys::F);Review.Sub=4;Review.Wait=SmokeTime+.2f;return;
        }
        Require(Screen==EDemoScreen::Explore,TEXT("Native F cannot refight the reloaded defeated group"));Review.Sub=0;
        Record(TEXT("direct-model-victory-native-F5-F9-F-no-refight"));Shot(TEXT("08-victory-no-refight.png"));break;
    case 8:
        Review.Phase=9;return;
    }
    if(Review.Phase!=99)++Review.Phase;Review.Wait=SmokeTime+.45f;
}
