#include "MaledictionGame.h"
#include "CombatDialogue.h"
#include "CombatHudLayout.h"
#include "CombatStageLayout.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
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
#include <sstream>

using namespace Malediction;
namespace {
TSharedPtr<FJsonObject> ForecastJSON(const ActionForecast& F){auto O=MakeShared<FJsonObject>();O->SetBoolField(TEXT("available"),F.Available);O->SetBoolField(TEXT("usesD20"),F.UsesD20);O->SetBoolField(TEXT("canTriggerBossTransition"),F.CanTriggerBossTransition);O->SetNumberField(TEXT("resourceGainMin"),F.ResourceGainMin);O->SetNumberField(TEXT("dc"),F.DC);O->SetNumberField(TEXT("hitChancePercent"),F.HitChancePercent);O->SetNumberField(TEXT("criticalChancePercent"),F.CriticalChancePercent);O->SetNumberField(TEXT("onHitDamageMin"),F.OnHitDamageMin);O->SetNumberField(TEXT("onHitDamageMax"),F.OnHitDamageMax);O->SetNumberField(TEXT("criticalDamageMin"),F.CriticalDamageMin);O->SetNumberField(TEXT("criticalDamageMax"),F.CriticalDamageMax);O->SetStringField(TEXT("reason"),UTF8_TO_TCHAR(F.Reason.c_str()));O->SetNumberField(TEXT("target"),F.Target);O->SetNumberField(TEXT("resourceCost"),F.ResourceCost);O->SetNumberField(TEXT("damageMin"),F.DamageMin);O->SetNumberField(TEXT("damageMax"),F.DamageMax);O->SetNumberField(TEXT("healingMin"),F.HealingMin);O->SetNumberField(TEXT("healingMax"),F.HealingMax);O->SetNumberField(TEXT("resourceGain"),F.ResourceGain);O->SetNumberField(TEXT("resourceAfterCost"),F.ResourceAfterCost);O->SetNumberField(TEXT("resourceAfterAction"),F.ResourceAfterAction);O->SetNumberField(TEXT("bleedDamage"),F.BleedDamage);O->SetNumberField(TEXT("bleedTurnsMin"),F.BleedTurnsMin);O->SetNumberField(TEXT("bleedTurnsMax"),F.BleedTurnsMax);O->SetNumberField(TEXT("deniedActionsMin"),F.DeniedActionsMin);O->SetNumberField(TEXT("deniedActionsMax"),F.DeniedActionsMax);O->SetBoolField(TEXT("defending"),F.Defending);O->SetBoolField(TEXT("escapes"),F.Escapes);O->SetBoolField(TEXT("canKill"),F.CanKill);O->SetBoolField(TEXT("guaranteedKill"),F.GuaranteedKill);return O;}
TArray<TSharedPtr<FJsonValue>> TextJSON(const TArray<FDemoTextDraw>& Lines){TArray<TSharedPtr<FJsonValue>> Out;for(const auto& L:Lines){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("text"),L.Text);O->SetNumberField(TEXT("x"),L.X);O->SetNumberField(TEXT("y"),L.Y);O->SetNumberField(TEXT("width"),L.Width);O->SetNumberField(TEXT("height"),L.Height);Out.Add(MakeShared<FJsonValueObject>(O));}return Out;}
void FighterState(std::ostream& O,const Fighter& F){O<<F.Name<<'|'<<static_cast<int>(F.Kind)<<'|'<<F.Id<<'|'<<F.Health<<'|'<<F.MaxHealth<<'|'<<F.Resource<<'|'<<F.MaxResource<<'|'<<F.Level<<'|'<<F.XP<<'|'<<F.XPReward<<'|'<<F.Defending<<'|'<<F.Stunned<<'|'<<F.BleedTurns<<'|'<<F.BleedDamage<<'|'<<F.TurnsTaken<<'|'<<F.Enraged<<'|'<<F.HeavyTelegraphed<<'|'<<F.SlamTelegraphed<<';';}
std::string ModelState(const CombatModel& M){std::ostringstream O;O<<static_cast<int>(M.Class)<<'|'<<M.Round<<'|'<<M.HealingDraughts<<'|'<<M.ResourceTonics<<'|'<<M.LastXPReward<<'|'<<M.Unarmed<<'|'<<M.HasRangedWeapon<<'|'<<static_cast<int>(M.Status())<<'|'<<M.FleeAllowed()<<';';FighterState(O,M.Player);for(const auto& E:M.Enemies)FighterState(O,E);for(const auto& L:M.Log)O<<L<<';';for(const auto& E:M.LastAnimations)O<<E.Actor<<'|'<<E.Target<<'|'<<static_cast<int>(E.Type)<<'|'<<static_cast<int>(E.Action)<<'|'<<E.Amount<<'|'<<E.Label<<';';return O.str();}
struct FForecastCase {FString Id,Menu,Control;AttackIntent Intent=AttackIntent::Normal;int Seed=1337,Outcome=-1;bool Gamepad=false,Statuses=false;ClassId Class=ClassId::Vampire;ActionId Action=ActionId::Attack;int Resource=99,MissingHealth=1,TargetHealth=100,TargetIndex=0;bool Keyboard=false,Tab=false,Unarmed=false,Secondary=true,LevelOne=false,EmptyItem=false,LongCaption=false,Playback=false,Telegraph=false,Boss=false;};
}

TSharedPtr<FJsonObject> AMaledictionHUD::SmokeForecastDrawJSON() const
{
    const auto& W=CombatForecastDrawWitness;
    bool Boss=false;for(const auto& Enemy:Combat.Enemies)Boss|=Enemy.Kind==EnemyKind::Boss;
    const auto Stage=MakeCombatStageLayout(Boss);TArray<CombatHudRect> HealthBoxes;TArray<TSharedPtr<FJsonValue>> HealthRows;
    auto InHealthRow=[](const FDemoTextDraw& Line,const CombatHudRect& Bounds){return FMath::Abs(Line.Y-Bounds.Y-CombatHudLayout::EnemyHealthTextInset)<.01f&&Line.X>=Bounds.X&&Line.X<Bounds.X+Bounds.W;};
    for(int Index=0;Index<static_cast<int>(Combat.Enemies.size());++Index) {
        const auto& Enemy=Combat.Enemies[static_cast<size_t>(Index)];
        const auto Actor=MakeCombatActor(Stage,{Combat.Class,Enemy.Kind,false,false},Index,static_cast<int>(Combat.Enemies.size()));
        const auto Bounds=CombatHudLayout::EnemyHealth(Actor.Foot.X,Enemy.Kind==EnemyKind::Boss);HealthBoxes.Add(Bounds);
        auto Row=MakeShared<FJsonObject>();auto Bar=MakeShared<FJsonObject>();Bar->SetNumberField(TEXT("x"),Bounds.X);Bar->SetNumberField(TEXT("y"),Bounds.Y);Bar->SetNumberField(TEXT("width"),Bounds.W);Bar->SetNumberField(TEXT("height"),Bounds.H);
        Row->SetObjectField(TEXT("bar"),Bar);Row->SetNumberField(TEXT("enemyIndex"),Index);
        const float HP=EnemyDisplayHP.IsValidIndex(Index)?EnemyDisplayHP[Index]:static_cast<float>(Enemy.Health);
        Row->SetStringField(TEXT("expectedText"),FString::Printf(TEXT("%d / %d"),FMath::Max(0,FMath::RoundToInt(HP)),Enemy.MaxHealth));
        TArray<FDemoTextDraw> Lines;for(const auto& Line:W.TargetLines)if(InHealthRow(Line,Bounds))Lines.Add(Line);
        Row->SetArrayField(TEXT("lines"),TextJSON(Lines));HealthRows.Add(MakeShared<FJsonValueObject>(Row));
    }
    TArray<FDemoTextDraw> DetailOrResultLines;for(const auto& Line:W.TargetLines){bool Health=false;for(const auto& Bounds:HealthBoxes)Health|=InHealthRow(Line,Bounds);if(!Health)DetailOrResultLines.Add(Line);}
    auto O=MakeShared<FJsonObject>();O->SetArrayField(TEXT("enemyHealth"),HealthRows);O->SetNumberField(TEXT("drawFrame"),static_cast<double>(W.DrawFrame));O->SetNumberField(TEXT("action"),W.Action);O->SetNumberField(TEXT("target"),W.Target);O->SetBoolField(TEXT("ready"),W.Ready);O->SetBoolField(TEXT("concrete"),W.Concrete);O->SetBoolField(TEXT("visible"),W.Visible);O->SetStringField(TEXT("text"),W.Text);O->SetStringField(TEXT("heading"),W.Heading);O->SetStringField(TEXT("description"),W.Description);O->SetStringField(TEXT("caption"),W.Caption);O->SetStringField(TEXT("captionSource"),W.CaptionSource);O->SetStringField(TEXT("eventCaption"),W.EventCaption);O->SetStringField(TEXT("modelState"),UTF8_TO_TCHAR(ModelState(Combat).c_str()));O->SetObjectField(TEXT("values"),ForecastJSON(W.Values));O->SetArrayField(TEXT("forecastLines"),TextJSON(W.ForecastLines));O->SetArrayField(TEXT("captionLines"),TextJSON(W.CaptionLines));O->SetArrayField(TEXT("descriptionLines"),TextJSON(W.DescriptionLines));O->SetArrayField(TEXT("targetLines"),TextJSON(DetailOrResultLines));return O;
}

void AMaledictionHUD::SmokeForecastReviewTick()
{
    static TArray<FForecastCase> Cases;static TArray<TSharedPtr<FJsonValue>> Results;static int Index=0,Stage=0;static float At=0;
    static FString Directory,HeldHover;static std::string Baseline;static TSharedPtr<FJsonObject> Frame;
    UGameViewportClient* Client=GetWorld()->GetGameViewport();FSceneViewport* Viewport=Client?Client->GetGameViewport():nullptr;const FInputDeviceId Device=IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
    auto Key=[&](FKey K){if(!Viewport){SmokeCheck(false,TEXT("Forecast review has a real viewport"));return;}const FKeyEvent E(K,FModifierKeysState(),Device,false,0,0);Viewport->OnKeyDown(Viewport->GetCachedGeometry(),E);Viewport->OnKeyUp(Viewport->GetCachedGeometry(),E);};
    auto Pointer=[&](const FString& Id,bool Press){const auto* B=Buttons.FindByPredicate([&](const FDemoButton& V){return V.Id==Id;});if(!Viewport||!B){SmokeCheck(false,TEXT("Forecast native control exists: ")+Id);return;}if(Press)SmokeCheck(B->Enabled,TEXT("Forecast native navigation control is enabled: ")+Id);
        const FIntPoint Size=Viewport->GetSizeXY();const float Scale=FMath::Min(Size.X/1280.f,Size.Y/720.f);const FVector2D Pixel((Size.X-1280*Scale)*.5f+(B->Pos.X+B->Size.X*.5f)*Scale,(Size.Y-720*Scale)*.5f+(B->Pos.Y+B->Size.Y*.5f)*Scale);const auto& G=Viewport->GetCachedGeometry();const FVector2D Absolute=G.LocalToAbsolute(FVector2D(Pixel.X/Size.X*G.GetLocalSize().X,Pixel.Y/Size.Y*G.GetLocalSize().Y));const TSet<FKey> None;if(!FSlateApplication::Get().IsRenderingOffScreen())Viewport->SetMouse(FMath::RoundToInt(Pixel.X),FMath::RoundToInt(Pixel.Y));Viewport->OnMouseMove(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::Invalid,0,FModifierKeysState()));
        if(Press){TSet<FKey> Down;Down.Add(EKeys::LeftMouseButton);Viewport->OnMouseButtonDown(G,FPointerEvent(Device,0,Absolute,Absolute,Down,EKeys::LeftMouseButton,0,FModifierKeysState()));Viewport->OnMouseButtonUp(G,FPointerEvent(Device,0,Absolute,Absolute,None,EKeys::LeftMouseButton,0,FModifierKeysState()));}
    };
    auto Next=[&](int S){Stage=S;At=SmokeTime;};
    if(Cases.IsEmpty()){
        if(SmokeTime<1)return;
        auto Add=[&](const TCHAR* Id,ClassId C,ActionId A,const TCHAR* Menu,const FString& Control)->FForecastCase&{FForecastCase F;F.Id=Id;F.Class=C;F.Action=A;F.Menu=Menu;F.Control=Control;Cases.Add(F);return Cases.Last();};
        auto Skill=[](ActionId A){return FString::Printf(TEXT("action_%d"),static_cast<int>(A));};
        Add(TEXT("vampire-normal-hover"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("melee"));
        Add(TEXT("vampire-ranged-hover"),ClassId::Vampire,ActionId::RangedAttack,TEXT("attack"),TEXT("ranged"));
        Add(TEXT("vampire-ranged-target-button"),ClassId::Vampire,ActionId::RangedAttack,TEXT("attack"),TEXT("ranged")).TargetIndex=1;
        Add(TEXT("vampire-overkill-siphon"),ClassId::Vampire,ActionId::LifeSiphon,TEXT("skills"),Skill(ActionId::LifeSiphon)).TargetIndex=1;
        auto& Siphon=Add(TEXT("vampire-siphon-keyboard-tab"),ClassId::Vampire,ActionId::LifeSiphon,TEXT("skills"),Skill(ActionId::LifeSiphon));Siphon.Keyboard=true;Siphon.Tab=true;
        Add(TEXT("draught-one-missing-health"),ClassId::Vampire,ActionId::HealingDraught,TEXT("items"),Skill(ActionId::HealingDraught));
        Add(TEXT("tonic-one-missing-resource"),ClassId::Vampire,ActionId::ResourceTonic,TEXT("items"),Skill(ActionId::ResourceTonic));
        Add(TEXT("full-health-disabled-draught"),ClassId::Vampire,ActionId::HealingDraught,TEXT("items"),Skill(ActionId::HealingDraught)).MissingHealth=0;
        Add(TEXT("full-resource-disabled-tonic"),ClassId::Vampire,ActionId::ResourceTonic,TEXT("items"),Skill(ActionId::ResourceTonic)).Resource=100;
        Add(TEXT("wolf-cleave-postcost59"),ClassId::Werewolf,ActionId::RendingCleave,TEXT("skills"),Skill(ActionId::RendingCleave)).Resource=89;
        Add(TEXT("wolf-cleave-postcost60"),ClassId::Werewolf,ActionId::RendingCleave,TEXT("skills"),Skill(ActionId::RendingCleave)).Resource=90;
        Add(TEXT("shackle-conditional-denial"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).TargetHealth=24;
        Add(TEXT("shackle-lethal-no-denial"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).TargetIndex=1;
        Add(TEXT("shackle-keyboard-denial"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).Keyboard=true;
        Add(TEXT("wolf-bite-capped-heal-bleed"),ClassId::Werewolf,ActionId::SavageBite,TEXT("skills"),Skill(ActionId::SavageBite));
        Add(TEXT("defend-hover"),ClassId::Vampire,ActionId::Defend,TEXT(""),TEXT("defend"));
        Add(TEXT("flee-hover"),ClassId::Vampire,ActionId::Flee,TEXT(""),TEXT("flee"));
        Add(TEXT("longest-existing-battle-caption"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).LongCaption=true;
        Add(TEXT("playback-hides-forecast"),ClassId::Vampire,ActionId::BloodProjectile,TEXT("skills"),Skill(ActionId::BloodProjectile)).Playback=true;
        Add(TEXT("locked-level-shackle"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).LevelOne=true;
        Add(TEXT("unarmed-normal-forecast"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("melee")).Unarmed=true;
        Add(TEXT("unarmed-secondary-forecast"),ClassId::Vampire,ActionId::RangedAttack,TEXT("attack"),TEXT("ranged")).Unarmed=true;
        Add(TEXT("empty-tonic-disabled"),ClassId::Vampire,ActionId::ResourceTonic,TEXT("items"),Skill(ActionId::ResourceTonic)).EmptyItem=true;
        Add(TEXT("defend-with-incoming-telegraph"),ClassId::Werewolf,ActionId::Defend,TEXT(""),TEXT("defend")).Telegraph=true;
        auto& DialoguePlayback=Add(TEXT("playback-dialogue-priority"),ClassId::Vampire,ActionId::BloodProjectile,TEXT("skills"),Skill(ActionId::BloodProjectile));DialoguePlayback.Playback=true;DialoguePlayback.LongCaption=true;
        auto& BossPlayback=Add(TEXT("boss-playback-single-caption"),ClassId::Vampire,ActionId::BloodProjectile,TEXT("skills"),Skill(ActionId::BloodProjectile));BossPlayback.Playback=true;BossPlayback.Boss=true;
        auto& CriticalMelee=Add(TEXT("critical-melee-keyboard"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("critical_melee"));CriticalMelee.Intent=AttackIntent::CriticalAttempt;CriticalMelee.Keyboard=true;
        auto& CriticalRanged=Add(TEXT("critical-ranged-hover"),ClassId::Vampire,ActionId::RangedAttack,TEXT("attack"),TEXT("critical_ranged"));CriticalRanged.Intent=AttackIntent::CriticalAttempt;
        auto& Hit=Add(TEXT("resolved-normal-hit"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("melee"));Hit.Playback=true;Hit.Seed=1;Hit.Outcome=1;
        auto& Miss=Add(TEXT("resolved-normal-miss"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("melee"));Miss.Playback=true;Miss.Seed=5;Miss.Outcome=0;
        auto& Critical=Add(TEXT("resolved-critical-hit"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("critical_melee"));Critical.Playback=true;Critical.Seed=2;Critical.Outcome=2;Critical.Intent=AttackIntent::CriticalAttempt;Critical.Keyboard=true;Critical.Gamepad=true;
        auto& NaturalCritical=Add(TEXT("resolved-natural20-critical"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("melee"));NaturalCritical.Playback=true;NaturalCritical.Seed=17;NaturalCritical.Outcome=2;
        auto& CriticalRangedResult=Add(TEXT("resolved-critical-ranged-hit"),ClassId::Vampire,ActionId::RangedAttack,TEXT("attack"),TEXT("critical_ranged"));CriticalRangedResult.Playback=true;CriticalRangedResult.Seed=2;CriticalRangedResult.Outcome=2;CriticalRangedResult.Intent=AttackIntent::CriticalAttempt;
        auto& CriticalMiss=Add(TEXT("resolved-critical-melee-miss"),ClassId::Vampire,ActionId::Attack,TEXT("attack"),TEXT("critical_melee"));CriticalMiss.Playback=true;CriticalMiss.Seed=5;CriticalMiss.Outcome=0;CriticalMiss.Intent=AttackIntent::CriticalAttempt;
        Add(TEXT("shackle-and-bleed-health-spacing"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle)).Statuses=true;
        auto& BossStatuses=Add(TEXT("boss-shackle-bleed-health-spacing"),ClassId::Necromancer,ActionId::SoulShackle,TEXT("skills"),Skill(ActionId::SoulShackle));BossStatuses.Boss=true;BossStatuses.Statuses=true;
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);const bool Safe=!Tag.IsEmpty()&&!Tag.Contains(TEXT(".."))&&!Tag.Contains(TEXT("/"))&&!Tag.Contains(TEXT("\\"))&&!Tag.Contains(TEXT(":"));SmokeCheck(Safe,TEXT("Forecast review has a safe unique tag"));if(!Safe){Smoke=false;FPlatformMisc::RequestExit(false);return;}
        Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ForecastReview")/Tag);FPaths::NormalizeDirectoryName(Directory);FString Data=FPaths::ConvertRelativePathToFull(FPlatformMisc::GetEnvironmentVariable(TEXT("MALEDICTION_DATA_DIR")));FPaths::NormalizeDirectoryName(Data);const bool Isolated=Data==Directory/TEXT("Data")&&Data.StartsWith(TEXT("K:/"),ESearchCase::IgnoreCase);SmokeCheck(Isolated,TEXT("Forecast review writes only isolated K: fixture data"));if(!Isolated){Smoke=false;FPlatformMisc::RequestExit(false);return;}IFileManager::Get().MakeDirectory(*Directory,true);SmokeBeginCaptureBinding();Brightness=1;Subtitles=true;ReducedMotion=false;At=SmokeTime;
    }
    if(Index>=Cases.Num()){
        if(SmokePendingCapture.IsValid())return;SmokeCheck(Results.Num()==Cases.Num()&&Cases.Num()==36&&SmokeQueuedCaptures==SmokeCapturedDraws&&SmokeInvalidCaptures==0,TEXT("All36 combat HUD/forecast/result/health fixtures have exact native capture bindings"));auto Report=MakeShared<FJsonObject>();Report->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Report->SetStringField(TEXT("reviewType"),TEXT("combat-hud-v2"));Report->SetStringField(TEXT("scope"),TEXT("Native hover, keyboard focus, target selection and menu navigation without combat mutation; actual preview text/line bounds, single caption priority and playback suppression. Direct visual inspection remains required."));Report->SetNumberField(TEXT("checks"),SmokeChecks);Report->SetNumberField(TEXT("renderWidth"),Viewport?Viewport->GetSizeXY().X:0);Report->SetNumberField(TEXT("renderHeight"),Viewport?Viewport->GetSizeXY().Y:0);Report->SetArrayField(TEXT("cases"),Results);TArray<TSharedPtr<FJsonValue>> Errors;for(const auto& E:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(E));Report->SetArrayField(TEXT("errors"),Errors);FString JSON;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&JSON));FFileHelper::SaveStringToFile(JSON,*(Directory/TEXT("Forecast-review.json")));SmokeEndCaptureBinding();Smoke=false;FPlatformMisc::RequestExit(false);return;
    }
    const auto& C=Cases[Index];
    if(!HeldHover.IsEmpty())Pointer(HeldHover,false);
    if(SmokeTime-At>12){SmokeCheck(false,C.Id+TEXT(": native forecast stage timed out"));HeldHover.Empty();++Index;Next(0);return;}
    if(Stage==0){HeldHover.Empty();SelectedClass=static_cast<int>(C.Class);Head=0;Complexion=0;Accent=0;CharacterName=TEXT("Bartholomew Blackwax");BeginCharacter();Combat=CombatModel(static_cast<std::uint32_t>(C.Seed));Combat.SetClass(C.Class,TCHAR_TO_UTF8(*CharacterName));Combat.SetDiceChecks(true);if(!C.LevelOne)Combat.GrantXP(260);Flags={TEXT("riot"),TEXT("cell_key"),TEXT("cell_open"),TEXT("service_key")};if(!C.Unarmed)Flags.Add(TEXT("weapon"));if(C.Secondary)Flags.Add(TEXT("armory_chest"));Area=C.Boss?5:2;Position=FVector2D(4.5,18.5);Camera=Position;Combat.Unarmed=C.Unarmed;Combat.HasRangedWeapon=C.Secondary;Combat.BeginBattle(C.Boss?std::vector<EnemyKind>{EnemyKind::Boss}:std::vector<EnemyKind>{EnemyKind::Guard,EnemyKind::Prisoner});Combat.Player.Health=Combat.Player.MaxHealth-C.MissingHealth;Combat.Player.Resource=C.Resource;Combat.HealingDraughts=Combat.ResourceTonics=1000;if(C.EmptyItem)Combat.ResourceTonics=0;Combat.Enemies[0].MaxHealth=Combat.Enemies[0].Health=C.TargetHealth;if(!C.Boss){Combat.Enemies[1].MaxHealth=100;Combat.Enemies[1].Health=1;}Combat.Enemies[0].HeavyTelegraphed=C.Telegraph;if(C.Statuses){Combat.Enemies[0].Stunned=1;Combat.Enemies[0].BleedTurns=2;Combat.Enemies[0].BleedDamage=7;}Target=C.Tab?1:0;CombatMenu=0;AnimationIndex=-1;DisplayHP=Combat.Player.Health;DisplayResource=Combat.Player.Resource;EnemyDisplayHP={static_cast<float>(C.TargetHealth)};if(!C.Boss)EnemyDisplayHP.Add(1);Dialogue.Empty();DialogueTime=0;ToastTime=0;ActiveTitle=TEXT("Action forecast review");SetScreen(EDemoScreen::Combat);
        if(C.LongCaption){FString Longest;for(EnemyKind K:{EnemyKind::Guard,EnemyKind::Prisoner,EnemyKind::Infected,EnemyKind::Undead,EnemyKind::Acolyte,EnemyKind::Boss})for(bool Hurt:{false,true})for(bool Opening:{false,true})for(int V=0;V<2;++V){const auto L=EnemyCombatLine(K,Hurt,Opening,V);FString Words=UTF8_TO_TCHAR(L.Text);if(Opening)Words+=TEXT("\n")+CharacterName+TEXT(": ")+UTF8_TO_TCHAR(PlayerCombatResponse(C.Class,C.Unarmed));const FString Text=FString(UTF8_TO_TCHAR(L.Speaker))+TEXT(": ")+Words;if(Text.Len()>Longest.Len()){Longest=Text;Speaker=UTF8_TO_TCHAR(L.Speaker);Dialogue=Words;}}DialogueTime=1000;}
        Baseline=ModelState(Combat);Next(1);return;}
    if(Stage==1&&SmokeTime-At>.8f){if(!C.Menu.IsEmpty())Pointer(C.Menu,true);Next(2);return;}
    if(Stage==2&&SmokeTime-At>.25f){if(C.Tab)Key(EKeys::Tab);else if(C.TargetIndex!=Target)Pointer(FString::Printf(TEXT("target_%d"),C.TargetIndex),true);
        if(C.Keyboard){const int Wanted=Buttons.IndexOfByPredicate([&](const FDemoButton& B){return B.Id==C.Control;});SmokeCheck(Wanted>=0,C.Id+TEXT(": keyboard action control exists"));if(Wanted>=0){Key(C.Gamepad?EKeys::Gamepad_DPad_Down:EKeys::Down);for(int I=0;I<Buttons.Num()&&Focus!=Wanted;++I)Key(C.Gamepad?EKeys::Gamepad_DPad_Down:EKeys::Down);}}else{HeldHover=C.Control;Pointer(HeldHover,false);}Next(3);return;}
    if(Stage==3&&SmokeTime-At>.3f){const auto Expected=Combat.ForecastAction(C.Action,Target,C.Intent);const auto& W=CombatForecastDrawWitness;SmokeCheck(ModelState(Combat)==Baseline&&Combat.Round==0&&AnimationIndex<0,C.Id+TEXT(": native menus/hover/focus/target changes consume no action or combat state"));SmokeCheck(W.DrawFrame==LastHUDDrawFrame&&W.Ready&&W.Concrete&&W.Action==static_cast<int>(C.Action)&&W.Target==Target&&W.Values.Available==Expected.Available,C.Id+TEXT(": actual current HUD describes the selected native action and target"));
        Frame=MakeShared<FJsonObject>();Frame->SetStringField(TEXT("id"),C.Id);Frame->SetStringField(TEXT("file"),C.Id+TEXT(".png"));Frame->SetStringField(TEXT("input"),C.Gamepad?TEXT("native gamepad focus/confirm"):C.Keyboard?TEXT("native keyboard focus"):TEXT("native pointer hover"));Frame->SetBoolField(TEXT("tabTarget"),C.Tab);Frame->SetBoolField(TEXT("nativeTargetButton"),C.TargetIndex!=0&&!C.Tab);Frame->SetBoolField(TEXT("combatStateUnchanged"),ModelState(Combat)==Baseline);Frame->SetBoolField(TEXT("playback"),C.Playback);Frame->SetStringField(TEXT("menu"),C.Menu);Frame->SetNumberField(TEXT("class"),static_cast<int>(C.Class));Frame->SetStringField(TEXT("selectedControl"),C.Control);Frame->SetNumberField(TEXT("expectedOutcome"),C.Outcome);Frame->SetNumberField(TEXT("expectedEnemyCount"),static_cast<int>(Combat.Enemies.size()));Frame->SetNumberField(TEXT("expectedAction"),static_cast<int>(C.Action));Frame->SetNumberField(TEXT("expectedTarget"),Target);Frame->SetObjectField(TEXT("expectedValues"),ForecastJSON(Expected));
        Frame->SetStringField(TEXT("expectedModelState"),UTF8_TO_TCHAR(Baseline.c_str()));Frame->SetStringField(TEXT("expectedCaptionSource"),C.LongCaption?TEXT("dialogue"):C.Playback?TEXT("event"):C.Telegraph?TEXT("telegraph"):C.Boss?TEXT("log"):TEXT("none"));if(C.LongCaption){FString Caption=Speaker+TEXT(": ")+Dialogue;Caption.ReplaceInline(TEXT("\n"),TEXT("  "));Frame->SetStringField(TEXT("expectedCaption"),Caption);}
        if(C.Playback){HeldHover.Empty();if(C.Gamepad)Key(EKeys::Gamepad_FaceButton_Bottom);else Pointer(C.Control,true);SmokeCheck(Combat.Round==1&&AnimationIndex>=0,C.Id+TEXT(": real native action starts exactly one turn"));Next(4);return;}
        SmokeQueueCapture(Directory/(C.Id+TEXT(".png")),Frame);Next(5);return;}
    if(Stage==4&&SmokeTime-At>.18f&&AnimationIndex>=0){if(C.Outcome>=0){const auto& Actual=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)].Check;const int Outcome=Actual.Critical?2:Actual.Hit?1:0;SmokeCheck(Actual.Rolled&&Outcome==C.Outcome&&Actual.Intent==C.Intent,C.Id+TEXT(": real seeded native action produced the intended visible result"));Frame->SetNumberField(TEXT("expectedRoll"),Actual.Roll);Frame->SetNumberField(TEXT("expectedDC"),Actual.DC);}if(!C.LongCaption){const auto& E=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];Frame->SetStringField(TEXT("expectedCaption"),E.Check.Rolled&&E.Check.Intent==AttackIntent::CriticalAttempt?(E.Action==ActionId::RangedAttack?TEXT("Critical ranged attempt"):TEXT("Critical melee attempt")):UTF8_TO_TCHAR(E.Label.empty()?AnimationName(E.Type):E.Label.c_str()));}SmokeCheck(!CombatForecastDrawWitness.Ready&&!CombatForecastDrawWitness.Visible&&CombatForecastDrawWitness.Text.IsEmpty()&&CombatForecastDrawWitness.ForecastLines.IsEmpty(),TEXT("Actual action playback never retains the previous selectable forecast"));SmokeQueueCapture(Directory/(C.Id+TEXT(".png")),Frame);Next(5);return;}
    if(Stage==5&&!SmokePendingCapture.IsValid()){Results.Add(MakeShared<FJsonValueObject>(Frame));Frame.Reset();HeldHover.Empty();++Index;Next(0);}
}
