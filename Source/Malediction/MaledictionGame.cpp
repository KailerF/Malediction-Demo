#include "MaledictionGame.h"
#include "CombatAnimation.h"
#include "WorldAnimation.h"
#include "CombatDialogue.h"
#include "MapArtLayout.h"
#include "WorldProjection.h"
#include "AppearanceModel.h"
#include "AuthoredAnimation.h"
#include "CombatStageLayout.h"
#include "VisualTextureLayout.h"
#include "StandingHeadContactData.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Materials/MaterialInterface.h"
#include "InputKeyEventArgs.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Widgets/SViewport.h"
#include "DynamicRHI.h"
#include "UnrealEngine.h"
#include "Framework/Application/SlateApplication.h"
#include <algorithm>
#include <cmath>

using namespace Malediction;
static FString U(const std::string& Value) { return UTF8_TO_TCHAR(Value.c_str()); }
static FString U(const char* Value) { return UTF8_TO_TCHAR(Value); }
static FString SkirmishKey(const Person& Person) {return U(Person.Kind==EnemyKind::Guard?Person.Id:Person.OpponentId);}
static float ReadWorldFlagNumber(const TSet<FString>& Flags,const FString& Prefix,float Default=0) {
    for(const FString& Flag:Flags)if(Flag.StartsWith(Prefix)) {
        const float Value=FCString::Atof(*Flag.Mid(Prefix.Len()));
        return FMath::IsFinite(Value)?Value:Default;
    }
    return Default;
}
static void WriteWorldFlagNumber(TSet<FString>& Flags,const FString& Prefix,float Value) {
    // One bounded entry replaces its previous value. Existing atomic save/load
    // persists this clock; no transient map can survive loading a different save.
    for(auto It=Flags.CreateIterator();It;++It)if(It->StartsWith(Prefix))It.RemoveCurrent();
    Flags.Add(Prefix+FString::Printf(TEXT("%.6f"),Value));
}
static CombatAnimationContext AnimationContext(const CombatModel& Model,const AnimationEvent& Event,bool /*LegacyRanged*/)
{
    CombatAnimationContext Context;
    const int Subject=AnimationPresentedActor(Event);
    Context.Class=Model.Class;Context.Player=Subject<0;
    if(Subject>=0&&Subject<static_cast<int>(Model.Enemies.size()))Context.Kind=Model.Enemies[static_cast<size_t>(Subject)].Kind;
    Context.Ranged=Context.Player&&IsAttackAnimation(Event.Type)&&Event.Action==ActionId::RangedAttack;
    return Context;
}

AMaledictionGameMode::AMaledictionGameMode()
{
    PlayerControllerClass = AMaledictionController::StaticClass();
    HUDClass = AMaledictionHUD::StaticClass();
    DefaultPawnClass = nullptr;
    bStartPlayersAsSpectators = false;
}
void AMaledictionController::BeginPlay()
{
    Super::BeginPlay();
    bShowMouseCursor = true;
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
    {
        Mode.SetWidgetToFocus(Viewport->GetGameViewportWidget());
    }
    // Canvas menus still use gameplay input. GameOnly uses permanent relative
    // capture and eats the click that acquires focus; GameAndUI forwards that
    // first click and retains absolute viewport mouse coordinates.
    SetInputMode(Mode);
}
bool AMaledictionController::InputKey(const FInputKeyEventArgs& Args)
{
    const bool Result = Super::InputKey(Args);
    if (AMaledictionHUD* HUD = Cast<AMaledictionHUD>(GetHUD()))
    {
        if (Args.Key == EKeys::LeftMouseButton && (Args.Event == IE_Pressed || Args.Event == IE_DoubleClick))
        {
            float X = 0, Y = 0;
            if (GetMousePosition(X, Y)) HUD->Click(X, Y);
            return true;
        }
        const bool RepeatNavigation = Args.Key == EKeys::Down || Args.Key == EKeys::Up
            || Args.Key == EKeys::Gamepad_DPad_Down || Args.Key == EKeys::Gamepad_DPad_Up
            || Args.Key == EKeys::BackSpace;
        if (!Args.Key.IsMouseButton() && (Args.Event == IE_Pressed || (Args.Event == IE_Repeat && RepeatNavigation)))
        {
            HUD->Key(Args.Key);
            return true;
        }
    }
    return Result;
}
void AMaledictionHUD::BeginPlay()
{
    Super::BeginPlay(); PrimaryActorTick.bCanEverTick = true; SetActorTickEnabled(true);
    FScreenResolutionArray Modes;
    const FDisplayMetrics& Displays=FSlateApplication::Get().GetCachedDisplayMetricsByRef();
    const FMonitorInfo* Monitor=Displays.MonitorInfo.IsValidIndex(GSystemResolution.MonitorIndex)
        ?&Displays.MonitorInfo[GSystemResolution.MonitorIndex]:Displays.MonitorInfo.FindByPredicate([](const FMonitorInfo& M){return M.bIsPrimary;});
    // Match SceneViewport::EnsureValidFullscreenResolution: global adapter
    // modes may belong to another output and are clamped on this monitor.
    if(GDynamicRHI&&Monitor)RHIGetAvailableResolutionsForDisplay(Modes,true,Monitor->NativeHandle);
    if(Modes.IsEmpty()&&Monitor)Modes.Emplace(Monitor->DisplayRect.Right-Monitor->DisplayRect.Left,Monitor->DisplayRect.Bottom-Monitor->DisplayRect.Top);
    DisplayModesKnown=!Modes.IsEmpty();
    // Driver supersampling modes can exceed the physical panel and still be
    // advertised by DXGI. Offer resolutions the native game window can show.
    for(const FScreenResolutionRHI& Mode:Modes)
        if(!Monitor||Monitor->NativeWidth<=0||Monitor->NativeHeight<=0
            ||(Mode.Width<=static_cast<uint32>(Monitor->NativeWidth)&&Mode.Height<=static_cast<uint32>(Monitor->NativeHeight)))
            FullscreenModes.AddUnique(FIntPoint(Mode.Width,Mode.Height));
    FString ModeList;for(const FIntPoint& Mode:FullscreenModes)ModeList+=FString::Printf(TEXT(" %dx%d"),Mode.X,Mode.Y);
    UE_LOG(LogTemp,Display,TEXT("MALEDICTION DISPLAY MODES: queried=%d monitorIndex=%d desktop=%dx%d native=%dx%d dpi=%d%s"),DisplayModesKnown,GSystemResolution.MonitorIndex,
        Monitor?Monitor->DisplayRect.Right-Monitor->DisplayRect.Left:0,Monitor?Monitor->DisplayRect.Bottom-Monitor->DisplayRect.Top:0,
        Monitor?Monitor->NativeWidth:0,Monitor?Monitor->NativeHeight:0,Monitor?Monitor->DPI:0,*ModeList);
    for (const FString& Name : { TEXT("vampire_atlas"), TEXT("werewolf_atlas"), TEXT("necromancer_atlas"), TEXT("enemies_atlas"), TEXT("additional_enemies_atlas"), TEXT("prison_props_atlas"), TEXT("prison_tiles_atlas"), TEXT("iron_bar_panel"), TEXT("vampire_unarmed_atlas"), TEXT("werewolf_unarmed_atlas"), TEXT("necromancer_unarmed_atlas"), TEXT("ui_chrome_atlas"), TEXT("ui_items_vfx_atlas"), TEXT("social_marker_atlas"), TEXT("vampire_heads_atlas"), TEXT("werewolf_heads_atlas"), TEXT("necromancer_heads_atlas"), TEXT("guard_world_atlas"), TEXT("rioter_world_atlas"), TEXT("experiment_world_atlas"), TEXT("unbound_world_atlas"), TEXT("acolyte_world_atlas"), TEXT("infected_world_atlas"), TEXT("inmate_world_atlas"), TEXT("candle_bloom"), TEXT("combat_effects_atlas"), TEXT("world_dressing_atlas"), TEXT("world_ground_dressing_atlas"), TEXT("vigil_furniture_atlas"), TEXT("world_floor_details_atlas") })
    {
        FString Asset=Name;
        if(Name==TEXT("vampire_atlas")||Name==TEXT("werewolf_atlas")||Name==TEXT("necromancer_atlas"))Asset+=TEXT("_v2");
        FString Path=TEXT("/Game/Art/")+Asset+TEXT(".")+Asset;
        Textures.Add(FName(*Name), LoadObject<UTexture2D>(nullptr,*Path));
    }
    Textures.Add(TEXT("menu_background"),LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/menu_background_v2.menu_background_v2")));
    AppearanceMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/M_UIAppearance.M_UIAppearance"));
    Textures.Add(TEXT("guard_chair"),LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/guard_chair.guard_chair")));
    Textures.Add(TEXT("wall_sconce"),LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/wall_sconce_views_v2.wall_sconce_views_v2")));
    Textures.Add(TEXT("infirmary_furniture_v1"),LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/infirmary_furniture_v1.infirmary_furniture_v1")));
    unsigned AuthoredCount=0;const AuthoredBank* Banks=AuthoredBanks(AuthoredCount);
    for(unsigned I=0;I<AuthoredCount;++I)if(ValidAuthoredBank(Banks[I])) {
        const FString Name=U(Banks[I].TextureName),Path=TEXT("/Game/Art/")+Name+TEXT(".")+Name;
        if(!Textures.Contains(FName(*Name)))Textures.Add(FName(*Name),LoadObject<UTexture2D>(nullptr,*Path));
        if(Banks[I].FurMaskTexture) {
            const FString MaskName=U(Banks[I].FurMaskTexture),MaskPath=TEXT("/Game/Art/")+MaskName+TEXT(".")+MaskName;
            if(!Textures.Contains(FName(*MaskName)))Textures.Add(FName(*MaskName),LoadObject<UTexture2D>(nullptr,*MaskPath));
        }
        if(Banks[I].ClothMaskTexture) {
            const FString MaskName=U(Banks[I].ClothMaskTexture),MaskPath=TEXT("/Game/Art/")+MaskName+TEXT(".")+MaskName;
            if(!Textures.Contains(FName(*MaskName)))Textures.Add(FName(*MaskName),LoadObject<UTexture2D>(nullptr,*MaskPath));
        }
    }
    for(const char* MapName:MapArtTextureNames)
    {
        const FString Name=U(MapName),Path=TEXT("/Game/Art/")+Name+TEXT(".")+Name;
        Textures.Add(FName(*Name),LoadObject<UTexture2D>(nullptr,*Path));
    }
    for(const FString& Name:{TEXT("combat_cellblock"),TEXT("combat_cold_passage"),TEXT("combat_vigil_room"),TEXT("combat_armory"),TEXT("combat_riot_gallery"),TEXT("combat_medical_chamber"),TEXT("combat_lower_ward"),TEXT("stone_projectile")})
    {
        const FString Path=TEXT("/Game/Art/")+Name+TEXT(".")+Name;
        Textures.Add(FName(*Name),LoadObject<UTexture2D>(nullptr,*Path));
    }
    for(int Chapter=0;Chapter<=7;++Chapter)for(const StoryBeat& Beat:StoryChapter(Chapter)) {
        const FString Name=U(Beat.Texture);
        if(!Textures.Contains(FName(*Name)))Textures.Add(FName(*Name),LoadObject<UTexture2D>(nullptr,*(TEXT("/Game/Art/")+Name+TEXT(".")+Name)));
    }
    TitleFont=LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/UnifrakturCook_Bold_Font.UnifrakturCook_Bold_Font"));
    BodyFont=LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Almendra_Regular_Font.Almendra_Regular_Font"));
    HeadingFont=LoadObject<UFont>(nullptr,TEXT("/Game/Fonts/Almendra_Bold_Font.Almendra_Bold_Font"));
    const TArray<FString> MusicFiles={ TEXT("exploration"),TEXT("battle"),TEXT("boss"),TEXT("ending") };
    const TArray<FString> VoiceFiles={TEXT("narrator_intro"),TEXT("guard_cards"),TEXT("guard_rum"),TEXT("guards_laugh"),TEXT("guard_b_laugh"),TEXT("guard_taunt"),TEXT("guard_alarm"),TEXT("boss_line"),TEXT("narrator_ending"),TEXT("vampire_exertion"),TEXT("werewolf_exertion"),TEXT("necromancer_exertion"),TEXT("boss_grunt"),TEXT("guard_combat_taunt"),TEXT("guard_combat_hurt"),TEXT("prisoner_combat_taunt"),TEXT("prisoner_combat_hurt"),TEXT("acolyte_combat_ritual"),TEXT("unbound_combat_taunt")};
    const TArray<FString> FXFiles={TEXT("bite"),TEXT("blood_drain"),TEXT("blood_lance"),TEXT("boss_magic"),TEXT("boss_stomp"),TEXT("bottle_cork"),TEXT("card_shuffle"),TEXT("card_slap"),TEXT("chain_break"),TEXT("claw_slash"),TEXT("deathly_shackle"),TEXT("door_open"),TEXT("enemy_sword"),TEXT("footstep_heavy"),TEXT("footstep_stone"),TEXT("heal"),TEXT("level_up"),TEXT("monster_roar"),TEXT("necromancer_hex"),TEXT("prison_ambience"),TEXT("raise_dead"),TEXT("rum_drink"),TEXT("rum_pour"),TEXT("soul_bolt"),TEXT("ui_click"),TEXT("ui_error"),TEXT("vampire_slash"),TEXT("victory"),TEXT("werewolf_howl"),TEXT("werewolf_rend"),TEXT("attack_whoosh"),TEXT("cloth_movement"),TEXT("magic_impact"),TEXT("blood_hit"),TEXT("fist_hit")};
    auto ImportSound=[this](const TArray<FString>& Names,const FString& Directory) {
        for(const FString& Name:Names) { FString Path=TEXT("/Game/Audio/")+Directory+TEXT("/")+Name+TEXT(".")+Name; Sounds.Add(FName(*Name),LoadObject<USoundWave>(nullptr,*Path)); }
    };
    ImportSound(MusicFiles,TEXT("Music")); ImportSound(VoiceFiles,TEXT("Voice")); ImportSound(FXFiles,TEXT("SFX"));
    ImportSound({TEXT("bow_release"),TEXT("crossbow_release"),TEXT("arrow_impact"),TEXT("bolt_impact")},TEXT("SFX"));
    ImportSound({TEXT("key_jingle")},TEXT("SFX"));
    ImportSound({TEXT("stone_throw"),TEXT("stone_impact"),TEXT("wall_collapse"),TEXT("experiment_distress")},TEXT("SFX"));
    for(int Chapter=0;Chapter<=7;++Chapter)for(const StoryBeat& Beat:StoryChapter(Chapter)) {
        const FString Name=U(Beat.Voice);
        if(!Name.IsEmpty()&&!Sounds.Contains(FName(*Name)))Sounds.Add(FName(*Name),LoadObject<USoundWave>(nullptr,*(TEXT("/Game/Audio/Voice/")+Name+TEXT(".")+Name)));
    }
    Combat.SetClass(ClassId::Vampire); Checkpoint=Combat;
    LoadSettings(); SetMusic(TEXT("exploration"));
    if(USoundWave* Sound=Sounds.FindRef(TEXT("prison_ambience"))) Ambience=UGameplayStatics::SpawnSound2D(this,Sound,.2f*SFXVolume,1,0,nullptr,false,false);
    Smoke=FParse::Param(FCommandLine::Get(),TEXT("MaledictionSmoke"));
    if(Smoke) { SmokeTime=0; SmokeStage=0; }
}
void AMaledictionHUD::SetScreen(EDemoScreen Next)
{
    DodgeTimeline.Reset();DodgeBank=nullptr;DodgeFlight={};DodgeUnavailable.Empty();DodgeReplaysSkipped=0;
    Screen=Next; ScreenTime=0; Focus=0; Naming=false; Buttons.Reset();Toast.Empty();ToastTime=0;
    PlayerTraversalState={};PlayerTraversal={};PlayerTraversalPose={};
    if(Next==EDemoScreen::Combat) SetMusic(Area==5?TEXT("boss"):TEXT("battle"));
    else if(Next==EDemoScreen::Ending) SetMusic(TEXT("ending"));
    else if(Next==EDemoScreen::Explore||Next==EDemoScreen::Main||Next==EDemoScreen::Creation) SetMusic(TEXT("exploration"));
}
void AMaledictionHUD::Notify(const FString& Text,float Seconds) { Toast=Text; ToastTime=Seconds; }
bool AMaledictionHUD::SupportsFullscreen(int Width,int Height) const {return DisplayModesKnown&&FullscreenModes.Contains(FIntPoint(Width,Height));}
void AMaledictionHUD::Unavailable(const FString& Id)
{
    Play(TEXT("ui_error"),.5f);
    if(Id==TEXT("continue")||Id==TEXT("load"))Notify(TEXT("No journey has been saved yet. Choose New Game to begin."));
    else if(Id==TEXT("4k")||Id==TEXT("fullscreen"))Notify(DisplayModesKnown
        ?(Id==TEXT("4k")?TEXT("4K fullscreen requires a display supporting 3840 x 2160. Choose 1080p or window mode on this display."):TEXT("This display does not support 1920 x 1080 fullscreen. Choose window mode."))
        :TEXT("Fullscreen display modes could not be detected. Window mode remains available."),6);
    else if(Id==TEXT("equip"))Notify(TEXT("Find the armory chest to unlock your secondary weapon."));
    else if(Id==TEXT("ranged"))Notify(U(Combat.UnavailableReason(ActionId::RangedAttack)));
    else if(Id==TEXT("heal"))Notify(Combat.HealingDraughts<=0?TEXT("You have no healing draughts."):TEXT("Your Health is already full."));
    else if(Id==TEXT("tonic"))Notify(Combat.ResourceTonics<=0?TEXT("You have no resource tonics."):TEXT("Your class resource is already full."));
    else if(Id==TEXT("flee"))Notify(TEXT("This encounter blocks the escape route. You must defeat these enemies."));
    else if(Id.StartsWith(TEXT("action_")))Notify(TEXT("This power needs its required level, enough class resource, and an available turn."));
    else Notify(TEXT("Wait for the current action to finish."));
}
void AMaledictionHUD::Say(const FString& Who,const FString& Text,float Seconds) { Speaker=Who;Dialogue=Text;DialogueTime=Seconds; }
void AMaledictionHUD::Tick(float Delta)
{
    Super::Tick(Delta); Time+=Delta; ScreenTime+=Delta;
    ToastTime=FMath::Max(0.f,ToastTime-Delta); DialogueTime=FMath::Max(0.f,DialogueTime-Delta); EncounterCooldown=FMath::Max(0.f,EncounterCooldown-Delta);
    if(Screen==EDemoScreen::Explore) {Combat.Unarmed=!Flags.Contains(TEXT("weapon"));Combat.HasRangedWeapon=Flags.Contains(TEXT("armory_chest"));UpdateWorldSkirmishes(Delta);MovePlayer(FMath::Min(Delta,.05f));}
    if(Screen==EDemoScreen::Intro) {
        StoryBeatTime+=Delta;
        if(StoryBeatIndex>=0&&StoryBeatIndex<static_cast<int>(StoryBeats.size())) {
            const auto& Beat=StoryBeats[static_cast<size_t>(StoryBeatIndex)];
            if(!StoryVoiceStarted&&StoryBeatTime>=Beat.VoiceLead) {if(Beat.Voice[0])Play(U(Beat.Voice),1,true);StoryVoiceStarted=true;}
            if(!StoryEffectStarted&&StoryBeatTime>=Beat.EffectLead) {PlayStoryEffect(Beat.Effect,Beat.EffectGain);StoryEffectStarted=true;}
            const int Painting=StoryPaintingPanel(Beat,StoryBeatTime,StoryBeatDuration);
            // Crossing markers, rather than equality, handles a slow render
            // frame without dropping or repeatedly firing a masonry sound.
            while(StoryLastPainting<Painting) {
                const char* Effect=StoryPaintingEffect(Beat,++StoryLastPainting);
                PlayStoryEffect(Effect,.55f);
            }
        }
        if(StoryBeatTime>=StoryBeatDuration)NextStoryBeat();
    }
    if(Screen==EDemoScreen::Combat && AnimationIndex>=0)
    {
        // Consume a large engine tick across event boundaries without losing its
        // remainder, and cross each contact/sound marker exactly once.
        float Remaining=FMath::Max(0.f,Delta);
        while(AnimationIndex>=0&&Remaining>0)
        {
            const auto E=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
            const CombatClip Clip=GetCombatClip(E.Type,AnimationContext(Combat,E,Flags.Contains(TEXT("ranged"))),ReducedMotion);
            const float Before=AnimationTime,Step=FMath::Min(Remaining,FMath::Max(0.f,Clip.Duration-AnimationTime));
            AnimationTime+=Step;Remaining-=Step;
            if(Before<Clip.Release*Clip.Duration&&AnimationTime>=Clip.Release*Clip.Duration)AnimationPhaseSound(E,false);
            if(Before<Clip.Impact*Clip.Duration&&AnimationTime>=Clip.Impact*Clip.Duration)
            {
                if(E.ReactionToken&&Combat.AwaitingReaction()&&Combat.PendingProjectile().Token==E.ReactionToken) {
                    Combat.ResolveProjectileReaction(E.ReactionToken,ReactionInputToken==E.ReactionToken?ReactionFirstPress:-1.f);
                }
                AnimationPhaseSound(E,true);
                if(IsAttackAnimation(E.Type)||E.Type==AnimationId::Drink||E.Type==AnimationId::Defend)
                {
                    // Rules resolve atomically, but their values are presented at
                    // this action's contact rather than on a later Hurt event.
                    for(int I=AnimationIndex+1;I<static_cast<int>(Combat.LastAnimations.size());++I)
                    {
                        const auto& Value=Combat.LastAnimations[static_cast<size_t>(I)];
                        if(IsAttackAnimation(Value.Type)||Value.Type==AnimationId::Drink||Value.Type==AnimationId::Defend
                            ||Value.Type==AnimationId::Flee||Value.Type==AnimationId::BossWindup||Value.Type==AnimationId::BossEnrage
                            ||Value.Type==AnimationId::Stunned||Value.Type==AnimationId::Bleed
                            ||Value.Type==AnimationId::Victory||Value.Type==AnimationId::LevelUp)break;
                        if(Value.Type==AnimationId::Hurt&&Value.Actor==E.Actor&&Value.Target==E.Target&&Value.Action==E.Action)ApplyAnimationValue(I);
                        else if((Value.Type==AnimationId::Heal||Value.Type==AnimationId::Resource)&&E.Actor<0&&Value.Actor<0&&Value.Action==E.Action)ApplyAnimationValue(I);
                    }
                }
            }
            if(AnimationTime+KINDA_SMALL_NUMBER<Clip.Duration)break;
            // The incoming actor may settle first. Keep the complete painted
            // player recovery before another actor or the next player action.
            if(DodgeTimeline.Token==E.ReactionToken&&DodgeTimeline.RecoveryRemaining(Time)>0)break;
            ++AnimationIndex;AnimationTime=0;
            while(AnimationIndex<static_cast<int>(Combat.LastAnimations.size())
                &&Combat.LastAnimations[static_cast<size_t>(AnimationIndex)].Type==AnimationId::Dodge
                &&DodgeTimeline.SuppressQueuedDodge(Combat.LastAnimations[static_cast<size_t>(AnimationIndex)].ReactionToken)) {
                ++DodgeReplaysSkipped;++AnimationIndex;
            }
            if(AnimationIndex>=static_cast<int>(Combat.LastAnimations.size()))
            {
                AnimationIndex=-1;DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);
                for(int I=0;I<EnemyDisplayHP.Num();++I) EnemyDisplayHP[I]=static_cast<float>(Combat.Enemies[static_cast<size_t>(I)].Health);
                if(Combat.BossTransitionPending())StartStoryChapter(6);else if(Combat.BattleOver()) FinishBattle();
            }
            else AnimationSound(Combat.LastAnimations[static_cast<size_t>(AnimationIndex)]);
        }
    }
    UpdateMix(); if(Smoke) SmokeTick(Delta);
}
void AMaledictionHUD::Key(FKey Pressed)
{
    MouseNavigation=false;
    float MouseX=0,MouseY=0;
    if(GetOwningPlayerController()->GetMousePosition(MouseX,MouseY)) {LastUIMouse=FVector2D(MouseX,MouseY);HaveUIMouse=true;}
    if(Naming)
    {
        const bool CancelName=Pressed==EKeys::Escape||Pressed==EKeys::Gamepad_FaceButton_Right||Pressed==EKeys::Gamepad_Special_Right;
        const bool ConfirmName=Pressed==EKeys::Enter||Pressed==EKeys::Gamepad_FaceButton_Bottom;
        if(CancelName||ConfirmName) {
            if(CancelName||CharacterName.TrimStartAndEnd().IsEmpty())CharacterName=NameBeforeEditing;
            Naming=false;return;
        }
        if(Pressed==EKeys::BackSpace) { CharacterName.LeftChopInline(1); return; }
        FString Letter=Pressed.GetFName().ToString();
        if(Pressed==EKeys::SpaceBar) Letter=TEXT(" ");
        if(Letter.Len()==1 && CharacterName.Len()<20) CharacterName+=Letter;
        return;
    }
    if(Pressed==EKeys::F5 && (Screen==EDemoScreen::Explore||Screen==EDemoScreen::Pause)) {Save();return;}
    if(Pressed==EKeys::F9 && Screen!=EDemoScreen::Combat && Screen!=EDemoScreen::Intro) {Load();return;}
    const bool Confirm=Pressed==EKeys::Enter||Pressed==EKeys::SpaceBar||Pressed==EKeys::Gamepad_FaceButton_Bottom;
    const bool Back=Pressed==EKeys::Escape||Pressed==EKeys::Gamepad_FaceButton_Right||Pressed==EKeys::Gamepad_Special_Right;
    if(Screen==EDemoScreen::Intro) {if(Confirm)NextStoryBeat();else if(Back)AdvanceIntro();return;}
    if(Screen==EDemoScreen::Explore)
    {
        if(Back) SetScreen(EDemoScreen::Pause);
        else if(Pressed==EKeys::F||Pressed==EKeys::Gamepad_FaceButton_Left)FightNearest();
        else if(Pressed==EKeys::E||Confirm) Interact();
        else if(Pressed==EKeys::I||Pressed==EKeys::Gamepad_FaceButton_Top) SetScreen(EDemoScreen::Inventory);
        else if(Pressed==EKeys::J||Pressed==EKeys::Tab||Pressed==EKeys::Gamepad_Special_Left) SetScreen(EDemoScreen::Journal);
        return;
    }
    if(Screen==EDemoScreen::Combat)
    {
        if(AnimationIndex>=0) {if(Pressed==EKeys::SpaceBar||Pressed==EKeys::Gamepad_FaceButton_Bottom)RecordDodgeInput();return;}
        if(Back) {CombatMenu=0;Focus=0;return;}
        if(Pressed==EKeys::Tab||Pressed==EKeys::Right||Pressed==EKeys::Gamepad_RightShoulder)
        { for(int I=0;I<static_cast<int>(Combat.Enemies.size());++I) { Target=(Target+1)%static_cast<int>(Combat.Enemies.size());if(Combat.Enemies[static_cast<size_t>(Target)].Health>0) break; } return; }
        const TArray<FKey> Digits={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
        int N=Digits.IndexOfByKey(Pressed);
        if(N>=0) {
            if(CombatMenu==0) {const TCHAR* Ids[]={TEXT("attack"),TEXT("skills"),TEXT("defend"),TEXT("items"),TEXT("flee")};if(N<5) Command(Ids[N]);}
            else if(CombatMenu==3) {if(N<4)Act(N%2==0?ActionId::Attack:ActionId::RangedAttack,N>=2?AttackIntent::CriticalAttempt:AttackIntent::Normal);}
            else if(CombatMenu==1) {auto Skills=ClassActions(Combat.Class,Combat.Player.Level);if(N<static_cast<int>(Skills.size())) Act(Skills[static_cast<size_t>(N)]);}
            else if(N==0) Act(ActionId::HealingDraught);else if(N==1) Act(ActionId::ResourceTonic);
            return;
        }
    }
    if(Back)
    {
        if(Screen==EDemoScreen::Pause||Screen==EDemoScreen::Inventory||Screen==EDemoScreen::Journal) SetScreen(EDemoScreen::Explore);
        else if(Screen==EDemoScreen::Settings) {SaveSettings();SetScreen(ReturnScreen);}
        else if(Screen==EDemoScreen::Creation) SetScreen(EDemoScreen::Main);
        return;
    }
    if(Pressed==EKeys::Down||Pressed==EKeys::Gamepad_DPad_Down) Focus=(Focus+1)%FMath::Max(1,Buttons.Num());
    if(Pressed==EKeys::Up||Pressed==EKeys::Gamepad_DPad_Up) Focus=(Focus+FMath::Max(1,Buttons.Num())-1)%FMath::Max(1,Buttons.Num());
    if(Confirm && Buttons.IsValidIndex(Focus)) {if(Buttons[Focus].Enabled)Command(Buttons[Focus].Id);else Unavailable(Buttons[Focus].Id);}
}
void AMaledictionHUD::Click(float X,float Y)
{
    MouseNavigation=true;
    FVector2D P((X-OX)/S,(Y-OY)/S);
    for(int I=Buttons.Num()-1;I>=0;--I) if(P.X>=Buttons[I].Pos.X&&P.Y>=Buttons[I].Pos.Y&&P.X<=Buttons[I].Pos.X+Buttons[I].Size.X&&P.Y<=Buttons[I].Pos.Y+Buttons[I].Size.Y)
    {Focus=I;if(Buttons[I].Enabled) Command(Buttons[I].Id);else Unavailable(Buttons[I].Id);return;}
}
void AMaledictionHUD::Command(const FString& Id)
{
    if(Id==TEXT("dodge")){RecordDodgeInput();return;}
    if(Id==TEXT("critical_melee")){Act(ActionId::Attack,AttackIntent::CriticalAttempt);return;}
    if(Id==TEXT("critical_ranged")){Act(ActionId::RangedAttack,AttackIntent::CriticalAttempt);return;}
    if(Id==TEXT("story_next")){NextStoryBeat();return;}
    if(Id==TEXT("story_skip")){AdvanceIntro();return;}
    Play(TEXT("ui_click"),.55f);
    if(Id==TEXT("retry_save")&&(Screen==EDemoScreen::Explore||Screen==EDemoScreen::Pause)) {Save();return;}
    if(Id==TEXT("fight_nearby")) {FightNearest();return;}
    if(Id==TEXT("new")) {Build=1;Eye=SelectedClass==0?0:SelectedClass==1?2:3;Head=FMath::Clamp(Head,0,AppearanceHeadCount-1);Complexion=FMath::Clamp(Complexion,0,AppearanceToneCount-1);Accent=FMath::Clamp(Accent,0,AppearanceClothCount-1);CreationHeads[SelectedClass]=Head;CreationTones[SelectedClass]=Complexion;CreationCloths[SelectedClass]=Accent;SetScreen(EDemoScreen::Creation);return;}
    if(Id==TEXT("continue")) {Load();return;}
    if(Id==TEXT("settings")) {ReturnScreen=Screen;SetScreen(EDemoScreen::Settings);return;}
    if(Id==TEXT("quit")) {SaveSettings();UKismetSystemLibrary::QuitGame(this,GetOwningPlayerController(),EQuitPreference::Quit,false);return;}
    if(Id==TEXT("back")) {if(Screen==EDemoScreen::Settings)SaveSettings();SetScreen(Screen==EDemoScreen::Settings?ReturnScreen:EDemoScreen::Main);return;}
    if(Id==TEXT("name")) {NameBeforeEditing=CharacterName;Naming=true;CharacterName.Empty();return;}
    if(Screen==EDemoScreen::Creation) {
        for(int Class=0;Class<3;++Class)if(Id==FString::Printf(TEXT("class%d"),Class)) {
            CreationHeads[SelectedClass]=Head;CreationTones[SelectedClass]=Complexion;CreationCloths[SelectedClass]=Accent;
            SelectedClass=Class;Head=CreationHeads[Class];Complexion=CreationTones[Class];Accent=CreationCloths[Class];
            Combat.SetClass(static_cast<ClassId>(Class));Build=1;Eye=Class==0?0:Class==1?2:3;return;
        }
        for(int Choice=0;Choice<AppearanceToneCount;++Choice)if(Id==FString::Printf(TEXT("tone_%d"),Choice)) {Complexion=Choice;CreationTones[SelectedClass]=Choice;return;}
        for(int Choice=0;Choice<AppearanceHeadCount;++Choice)if(Id==FString::Printf(TEXT("head_%d"),Choice)) {Head=Choice;CreationHeads[SelectedClass]=Choice;return;}
        for(int Choice=0;Choice<AppearanceClothCount;++Choice)if(Id==FString::Printf(TEXT("accent_%d"),Choice)) {Accent=Choice;CreationCloths[SelectedClass]=Choice;return;}
    }
    if(Id==TEXT("start")) {Build=1;Eye=SelectedClass==0?0:SelectedClass==1?2:3;BeginCharacter();return;}
    if(Id==TEXT("resume")) {SetScreen(EDemoScreen::Explore);return;}
    if(Id==TEXT("save")) {Save();return;}
    if(Id==TEXT("load")) {Load();return;}
    if(Id==TEXT("inventory")) {SetScreen(EDemoScreen::Inventory);return;}
    if(Id==TEXT("journal")) {SetScreen(EDemoScreen::Journal);return;}
    if(Id==TEXT("main")) {if(HasCharacter&&Screen!=EDemoScreen::Combat&&Screen!=EDemoScreen::Defeat)Save(true);SetScreen(EDemoScreen::Main);return;}
    if(Id==TEXT("retry")) {RetryBattle();return;}
    if(Id==TEXT("attack")) {CombatMenu=3;Focus=0;return;}
    if(Id==TEXT("melee")) {Act(ActionId::Attack);return;}
    if(Id==TEXT("ranged")) {Act(ActionId::RangedAttack);return;}
    if(Id==TEXT("defend")) {Act(ActionId::Defend);return;}
    if(Id==TEXT("flee")) {Act(ActionId::Flee);return;}
    if(Id==TEXT("skills")) {CombatMenu=1;Focus=0;return;}
    if(Id==TEXT("items")) {CombatMenu=2;Focus=0;return;}
    if(Id==TEXT("combatback")) {CombatMenu=0;Focus=0;return;}
    if(Id.StartsWith(TEXT("action_"))) {Act(static_cast<ActionId>(FCString::Atoi(*Id.Mid(7))));return;}
    if(Id.StartsWith(TEXT("target_"))) {Target=FCString::Atoi(*Id.Mid(7));return;}
    if(Id==TEXT("heal")) {const int Restored=ConsumableRecoveryAmount(ActionId::HealingDraught,Combat.Player);if(Combat.HealingDraughts>0&&Restored>0) {--Combat.HealingDraughts;Combat.Player.Health+=Restored;Play(TEXT("heal"));Save(true);Notify(FString::Printf(TEXT("Healing draught: restored %d Health."),Restored));}return;}
    if(Id==TEXT("tonic")) {const int Restored=ConsumableRecoveryAmount(ActionId::ResourceTonic,Combat.Player);if(Combat.ResourceTonics>0&&Restored>0) {--Combat.ResourceTonics;Combat.Player.Resource+=Restored;Play(TEXT("heal"));Save(true);Notify(FString::Printf(TEXT("Resource tonic: restored %d %s."),Restored,*U(ResourceName(Combat.Class))));}return;}
    if(Id==TEXT("equip")) {if(Flags.Contains(TEXT("armory_chest"))) {if(Flags.Contains(TEXT("ranged")))Flags.Remove(TEXT("ranged"));else Flags.Add(TEXT("ranged"));Save(true);}return;}
    if(Id.StartsWith(TEXT("mix_")))
    { FString Group=Id.Mid(4,Id.Len()-5);float D=Id.EndsWith(TEXT("+"))?.1f:-.1f;float* V=Group==TEXT("music")?&MusicVolume:Group==TEXT("voice")?&VoiceVolume:&SFXVolume;*V=FMath::Clamp(*V+D,0.f,1.f);UpdateMix();return; }
    if(Id==TEXT("motion")) {ReducedMotion=!ReducedMotion;return;}
    if(Id==TEXT("subtitles")) {Subtitles=!Subtitles;return;}
    if(Id==TEXT("brightness")) {Brightness+=.15f;if(Brightness>1.5f)Brightness=.85f;return;}
    if(Id==TEXT("fullscreen")) {if(SupportsFullscreen(1920,1080))GetOwningPlayerController()->ConsoleCommand(TEXT("r.SetRes 1920x1080f"));else Unavailable(Id);return;}
    if(Id==TEXT("window")) {GetOwningPlayerController()->ConsoleCommand(TEXT("r.SetRes 1280x720w"));return;}
    if(Id==TEXT("4k")) {if(SupportsFullscreen(3840,2160))GetOwningPlayerController()->ConsoleCommand(TEXT("r.SetRes 3840x2160f"));else Unavailable(Id);return;}
}
void AMaledictionHUD::BeginCharacter()
{
    if(CharacterName.TrimStartAndEnd().IsEmpty()) CharacterName=TEXT("The Condemned");
    Combat=CombatModel(1337); Combat.SetClass(static_cast<ClassId>(SelectedClass),TCHAR_TO_UTF8(*CharacterName));Combat.Unarmed=true;
    Area=0;Position=FVector2D(9.5,9.5);PlayerGait={};Flags.Empty();Cleared.Empty();Notes.Empty();WorldEnemyMemory.clear();ActiveWorldEngagement={};HasCharacter=true;Camera=Position;
    SetScreen(EDemoScreen::Explore);Save(true);
    Say(TEXT("YOU AWAKEN"),TEXT("Cold iron. A locked cell. Move with WASD or the arrows. Approach the gate and press E. Beyond it, guards play cards."),12);
    StartRiot();
}
void AMaledictionHUD::StartRiot() { StartStoryChapter(0); }
void AMaledictionHUD::StartStoryChapter(int Chapter)
{
    StoryBeats=StoryChapter(Chapter);StoryChapterId=Chapter;StoryBeatIndex=-1;
    ToastTime=0;DialogueTime=0;SetScreen(EDemoScreen::Intro);NextStoryBeat();
}
void AMaledictionHUD::NextStoryBeat()
{
    if(Voice)Voice->Stop();
    StopStoryEffects();
    if(++StoryBeatIndex>=static_cast<int>(StoryBeats.size())){AdvanceIntro();return;}
    const StoryBeat& Beat=StoryBeats[static_cast<size_t>(StoryBeatIndex)];
    StoryBeatTime=0;StoryLastPainting=StoryPaintingPanel(Beat,0,1);StoryVoiceStarted=false;StoryEffectStarted=false;
    USoundWave* Spoken=Sounds.FindRef(FName(UTF8_TO_TCHAR(Beat.Voice)));
    StoryBeatDuration=(Spoken?FMath::Max(3.f,Spoken->Duration+1.f):FMath::Max(5.f,U(Beat.Text).Len()*.06f))+Beat.VoiceLead;
    if(Spoken&&Beat.VoiceLead<=0){Play(U(Beat.Voice),1,true);StoryVoiceStarted=true;}
    if(Beat.EffectLead<=0){PlayStoryEffect(Beat.Effect,Beat.EffectGain);StoryEffectStarted=true;}
    Say(U(Beat.Speaker),U(Beat.Text),StoryBeatDuration+.2f);
}
void AMaledictionHUD::PlayStoryEffect(const char* Name,float Gain)
{
    if(!Name[0])return;
    StoryEffect=Play(U(Name),Gain);
    if(IsValid(StoryEffect))StoryEffects.Add(StoryEffect);
}
void AMaledictionHUD::StopStoryEffects()
{
    // A skipped painting must not leave its scream or falling masonry in the
    // following scene. These are only this beat's cues, never music/ambience.
    for(const auto& Effect:StoryEffects)if(IsValid(Effect))Effect->Stop();
    StoryEffects.Reset();StoryEffect=nullptr;
}
void AMaledictionHUD::AdvanceIntro()
{
    if(Voice)Voice->Stop();DialogueTime=0;
    StopStoryEffects();
    const int Finished=StoryChapterId;StoryChapterId=-1;StoryBeats.clear();
    if(Finished==0) {
        Flags.Add(TEXT("riot"));Flags.Add(TEXT("opening_guards_dead"));Flags.Add(TEXT("story_origin"));
        for(const auto& P:WorldRooms()[0].People)if(P.Name=="Gaoler Brack"||P.Name=="Gaoler Hobb"||P.Name=="Gaoler Rusk")Cleared.Add(U(P.Id));
        SetScreen(EDemoScreen::Explore);Position=FVector2D(9.5,9.5);PlayerGait={};Camera=Position;
        Say(TEXT("A KEY WITHIN REACH"),TEXT("Rusk lies outside your bars. Approach the gate and press E to take his key; then press E again to unlock your cell."),9);
    } else if(Finished==7) {
        Flags.Add(TEXT("escaped"));SetScreen(EDemoScreen::Ending);
    } else if(Finished==6) {
        Combat.ContinueBossSecondPhase();SetScreen(EDemoScreen::Combat);
    } else {
        if(Finished>0)Flags.Add(FString::Printf(TEXT("story_room_%d"),Finished));
        SetScreen(EDemoScreen::Explore);EncounterCooldown=2;
    }
    if(Finished!=6)Save(true);
}
bool AMaledictionHUD::Walkable(float X,float Y) const
{
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];
    for(float DX:{-.19f,.19f}) for(float DY:{-.12f,.12f}) {
        const int TX=FMath::FloorToInt(X+DX),TY=FMath::FloorToInt(Y+DY);
        Tile V=TileAt(Room,TX,TY); if(!TileSupportsWalking(V))return false;
        if(Area==0&&!Flags.Contains(TEXT("riot"))&&IsOpeningCellDoorway(TX,TY))return false;
    }
    for(const auto& P:Room.Props) if(P.Blocking && !(P.Id=="riot_gate"&&Flags.Contains(TEXT("cell_open"))) && PropBlocksPosition(P,X,Y,.19,.12))return false;
    return X>.4f&&Y>.4f&&X<Room.Width-.4f&&Y<Room.Height-.4f;
}
float AMaledictionHUD::WorldSkirmishTime(const Person& Person) const
{
    return FMath::Clamp(ReadWorldFlagNumber(Flags,TEXT("riot_clash_time:")+SkirmishKey(Person)+TEXT(":")),0.f,120.f);
}
WorldSkirmishMotion AMaledictionHUD::WorldSkirmishState(const Room& Room,const Person& Person) const
{
    if(Person.OpponentId.empty()||!Flags.Contains(TEXT("riot")))return {};
    const FString Key=SkirmishKey(Person);
    const bool Finished=Flags.Contains(TEXT("riot_clash_done:")+Key);
    const bool Interrupted=Flags.Contains(TEXT("riot_clash_interrupted:")+Key);
    // Older saves may have defeated one of these actors before this feature.
    // Do not invent a fresh duel against someone who no longer exists.
    if(!Finished&&!Interrupted&&(Cleared.Contains(U(Person.Id))||Cleared.Contains(U(Person.OpponentId))))return {};
    auto State=SampleWorldSkirmish(Room,Person,Finished?120.f:WorldSkirmishTime(Person));
    if(!State.Valid)return State;
    if(Interrupted&&!Finished) {
        State.Walking=State.Attacking=State.Reacting=false;
        State.Speed=State.VelocityX=State.VelocityY=0;
    }
    State.HealthFraction=FMath::Clamp(ReadWorldFlagNumber(Flags,TEXT("riot_clash_health:")+U(Person.Id)+TEXT(":"),State.HealthFraction),0.f,1.f);
    if(Cleared.Contains(U(Person.Id))||State.Defeated) {
        State.Defeated=true;State.HealthFraction=0;State.Walking=State.Attacking=false;
        State.Speed=State.VelocityX=State.VelocityY=0;State.Reaction=AnimationId::Death;
        if(Finished||Interrupted) {
            const CombatAnimationContext Context{Combat.Class,Person.Kind,false,false};
            State.ReactionElapsed=GetCombatClip(AnimationId::Death,Context,false).Duration;State.Reacting=false;
        }
    }
    return State;
}
WorldActorMotion AMaledictionHUD::WorldPersonMotion(const Room& Room,const Person& Person) const
{
    auto Motion=SampleWorldPerson(Room,Person,Time,ReducedMotion);
    const auto Clash=WorldSkirmishState(Room,Person);
    const CombatAnimationContext Context{Combat.Class,Person.Kind,false,false};
    if(Clash.Valid) {
        Motion.X=Clash.WorldX;Motion.Y=Clash.WorldY;Motion.VelocityX=Clash.VelocityX;Motion.VelocityY=Clash.VelocityY;
        Motion.Speed=Clash.Speed;Motion.NPCTravelDistance=Clash.TravelDistance;Motion.Facing=Clash.Facing;
        Motion.Patrolling=Clash.Walking;Motion.Social=SocialAction::Idle;
        Motion.Motion=SampleWorldDistanceLocomotion(Context,Time,Clash.TravelDistance,Clash.Speed,Clash.Facing,0,ReducedMotion);
    }
    if(const auto* Memory=FindWorldEnemyMemory(WorldEnemyMemory,Person.Id)) {
        // A retreat survivor holds the actual engaged position. Rendering,
        // interaction, minimap and the next proximity query share this sample.
        Motion.X=Memory->X;Motion.Y=Memory->Y;Motion.VelocityX=Motion.VelocityY=Motion.Speed=0;
        Motion.Patrolling=false;Motion.Social=SocialAction::Idle;
        Motion.Motion=SampleWorldDistanceLocomotion(Context,Time,Motion.NPCTravelDistance,0,Motion.Facing,0,ReducedMotion);
    }
    return Motion;
}
bool AMaledictionHUD::WorldPersonCanEngage(const Room& Room,const Person& Person) const
{
    return WorldPersonPresent(Person,Flags.Contains(TEXT("riot")))&&!Cleared.Contains(U(Person.Id))&&!WorldSkirmishState(Room,Person).Defeated;
}
void AMaledictionHUD::UpdateWorldSkirmishes(float Delta)
{
    if(Screen!=EDemoScreen::Explore||!Flags.Contains(TEXT("riot"))||Area<0||Area>=static_cast<int>(WorldRooms().size()))return;
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];bool SaveAftermath=false;
    for(const Person& Guard:Room.People) {
        if(Guard.Kind!=EnemyKind::Guard||Guard.OpponentId.empty())continue;
        const FString Key=SkirmishKey(Guard);
        if(Flags.Contains(TEXT("riot_clash_done:")+Key)||Flags.Contains(TEXT("riot_clash_interrupted:")+Key))continue;
        const auto Before=WorldSkirmishState(Room,Guard);if(!Before.Valid)continue;
        const float Elapsed=WorldSkirmishTime(Guard);
        const float Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(Before.WorldX,Before.WorldY)));
        const bool Audible=Distance<10&&HasInteractionLine(Room,static_cast<float>(Position.X),static_cast<float>(Position.Y),Before.WorldX,Before.WorldY,true);
        // The clash starts when encountered, not while the player is in another
        // room or reading its story. Once started it has one finite outcome.
        if(Elapsed==0&&(!Audible||Distance>6.5f))continue;
        const float Next=FMath::Min(Before.Duration,Elapsed+FMath::Clamp(Delta,0.f,.10f));
        const auto After=SampleWorldSkirmish(Room,Guard,Next);
        WriteWorldFlagNumber(Flags,TEXT("riot_clash_time:")+Key+TEXT(":"),Next);
        if(Audible) {
            const float Gain=FMath::Clamp(1.f-Distance/12.f,.12f,.72f);
            if(After.StrikeIndex>Before.StrikeIndex)Play(TEXT("attack_whoosh"),Gain*.42f);
            if(After.LastContactIndex>Before.LastContactIndex) {
                // This is one pair event. Drawing the second actor cannot
                // trigger a duplicate hit, and a resumed clock never replays it.
                Play((After.LastContactIndex%2)==0?TEXT("fist_hit"):TEXT("vampire_slash"),Gain*.65f);
                Play(TEXT("blood_hit"),Gain*.23f);
            }
            if(After.TravelDistance>Before.TravelDistance) {
                const CombatAnimationContext Context{Combat.Class,EnemyKind::Guard,false,false};
                const auto Walk=SampleAuthoredLocomotion(Context,static_cast<AuthoredDirection>(After.Facing),true,Time,After.TravelDistance);
                const double HalfStride=Walk?AuthoredWalkStride(*Walk.Pose.Bank)*.5:0.55;
                if(HalfStride>0&&std::floor(After.TravelDistance/HalfStride)>std::floor(Before.TravelDistance/HalfStride))Play(TEXT("footstep_stone"),Gain*.28f);
            }
        }
        if(After.Finished) {
            Cleared.Add(U(After.LoserId));Flags.Add(TEXT("riot_clash_done:")+Key);SaveAftermath=true;
        }
    }
    if(SaveAftermath)Save(true);
}
void AMaledictionHUD::InterruptWorldSkirmish(const Room& Room,const Person& Person)
{
    const auto State=WorldSkirmishState(Room,Person);
    if(!State.Valid||State.Finished||Flags.Contains(TEXT("riot_clash_interrupted:")+SkirmishKey(Person)))return;
    // Engaging one faction never recruits its opponent. Both keep their actual
    // positions and wounds; the interrupted encounter cannot restart on flee.
    Flags.Add(TEXT("riot_clash_interrupted:")+SkirmishKey(Person));
    for(const auto& Actor:Room.People)if(Actor.Id==Person.Id||Actor.Id==Person.OpponentId) {
        const auto At=SampleWorldSkirmish(Room,Actor,WorldSkirmishTime(Person));
        WriteWorldFlagNumber(Flags,TEXT("riot_clash_health:")+U(Actor.Id)+TEXT(":"),At.HealthFraction);
        if(At.Defeated)Cleared.Add(U(Actor.Id));
    }
}
std::vector<WorldEnemySnapshot> AMaledictionHUD::WorldEngagementSnapshots(const Room& Room) const
{
    std::vector<WorldEnemySnapshot> Snapshots;Snapshots.reserve(Room.People.size());
    for(const auto& Person:Room.People) {
        const auto At=WorldPersonMotion(Room,Person);const auto Clash=WorldSkirmishState(Room,Person);
        float Health=Clash.Valid?Clash.HealthFraction:1.f;
        if(const auto* Memory=FindWorldEnemyMemory(WorldEnemyMemory,Person.Id))
            Health=Memory->MaxHealth>0?static_cast<float>(Memory->Health)/Memory->MaxHealth:0;
        Snapshots.push_back({Person.Id,At.X,At.Y,WorldPersonCanEngage(Room,Person),Cleared.Contains(U(Person.Id)),Clash.Defeated,Health});
    }
    return Snapshots;
}
bool AMaledictionHUD::RecordWorldSkirmishBattle()
{
    if(Area<0||Area>=static_cast<int>(WorldRooms().size()))return false;
    const auto Result=Combat.Won()?WorldGroupResult::Victory:Combat.Fled()?WorldGroupResult::Retreat:WorldGroupResult::Defeat;
    const auto Settlement=SettleWorldEngagement(ActiveWorldEngagement,Combat.Enemies,Result);
    if(!ApplyWorldGroupSettlement(ActiveWorldEngagement,Settlement,WorldEnemyMemory))return false;
    for(const auto& Id:Settlement.DefeatedIds) {
        Cleared.Add(U(Id));
        for(const auto& Member:ActiveWorldEngagement.Members)if(Member.PersonId==Id)Cleared.Add(U(Member.EncounterId));
    }
    // Keep the older duel health flags coherent for its non-recruited opponent
    // and corpse renderer. Never write another faction into a battle slot.
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];
    for(size_t I=0;I<ActiveWorldEngagement.Members.size();++I)for(const auto& Person:Room.People)
        if(Person.Id==ActiveWorldEngagement.Members[I].PersonId&&!Person.OpponentId.empty()) {
            const auto& Enemy=Combat.Enemies[I];
            WriteWorldFlagNumber(Flags,TEXT("riot_clash_health:")+U(Person.Id)+TEXT(":"),
                Enemy.MaxHealth>0?FMath::Max(0.f,static_cast<float>(Enemy.Health)/Enemy.MaxHealth):0.f);
            break;
        }
    return true;
}
void AMaledictionHUD::MovePlayer(float Delta)
{
    auto PC=GetOwningPlayerController(); if(!PC)return;
    FVector2D Direction;
    Direction.X=(PC->IsInputKeyDown(EKeys::D)||PC->IsInputKeyDown(EKeys::Right)?1:0)-(PC->IsInputKeyDown(EKeys::A)||PC->IsInputKeyDown(EKeys::Left)?1:0)+PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    Direction.Y=(PC->IsInputKeyDown(EKeys::S)||PC->IsInputKeyDown(EKeys::Down)?1:0)-(PC->IsInputKeyDown(EKeys::W)||PC->IsInputKeyDown(EKeys::Up)?1:0)-PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    if(Direction.Size()<.2f)Direction=FVector2D::ZeroVector;
    else {
        const WorldProjectionPoint Logical=ScreenMovementToWorld(static_cast<float>(Direction.X),static_cast<float>(Direction.Y));
        Direction=FVector2D(Logical.X,Logical.Y);Direction.Normalize();
    }
    const FVector2D PreviousPosition=Position;
    if(!Direction.IsNearlyZero()) {if(FMath::Abs(Direction.X)>FMath::Abs(Direction.Y))Facing=Direction.X>0?1:3;else Facing=Direction.Y>0?0:2;}
    // A diagnostic can exercise a new bank before every identity is ready.
    // Ordinary play enables sprint only when every approved class/head/view
    // has its own real run and canonical rest, avoiding direction-dependent speed.
    static const bool CompleteRunSet=[] {
        for(int ClassIndex=0;ClassIndex<3;++ClassIndex)for(int HeadIndex=0;HeadIndex<4;++HeadIndex)for(int View=0;View<4;++View) {
            CombatAnimationContext C{};C.Player=true;C.Class=static_cast<ClassId>(ClassIndex);
            if(!ResolveAuthoredTraversal(C,static_cast<AuthoredDirection>(View),{true,true,0},true,HeadIndex).RunAvailable)return false;
        }
        return true;
    }();
    PlayerTraversalEnabled=CompleteRunSet||FParse::Param(FCommandLine::Get(),TEXT("MaledictionRunReview"));
    const float StickMagnitude=FMath::Sqrt(FMath::Square(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX))+FMath::Square(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY)));
    CombatAnimationContext WalkContext{};WalkContext.Player=true;WalkContext.Class=Combat.Class;
    const bool PreviouslyMissingRun=PlayerTraversal.MissingRun;
    PlayerTraversal=ResolveAuthoredTraversal(WalkContext,static_cast<AuthoredDirection>(Facing),
        {!Direction.IsNearlyZero(),PlayerTraversalEnabled&&(PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift)),PlayerTraversalEnabled?StickMagnitude:0.f},true,Head);
    if(PlayerTraversal.MissingRun&&!PreviouslyMissingRun&&FParse::Param(FCommandLine::Get(),TEXT("MaledictionRunReview")))
        Notify(TEXT("Run diagnostic: no authored run for this class and view."),3);
    float Speed=2.0f*Delta*PlayerTraversal.SpeedScale;
    const FString ExitLockReason=DoorReason();bool RejectedLockedExit=false;
    auto AcceptPosition=[&](float X,float Y) {
        if(X>50.8f&&FMath::Abs(Y-18.5f)<2.5f&&!ExitLockReason.IsEmpty()) {
            RejectedLockedExit=true;return false;
        }
        return Walkable(X,Y);
    };
    if(AcceptPosition(static_cast<float>(Position.X+Direction.X*Speed),static_cast<float>(Position.Y)))Position.X+=Direction.X*Speed;
    if(AcceptPosition(static_cast<float>(Position.X),static_cast<float>(Position.Y+Direction.Y*Speed)))Position.Y+=Direction.Y*Speed;
    if(RejectedLockedExit)Notify(ExitLockReason);
    const double PreviousGaitDistance=PlayerGait.Distance;
    AdvanceWorldGait(PlayerGait,static_cast<float>(PreviousPosition.X),static_cast<float>(PreviousPosition.Y),
        static_cast<float>(Position.X),static_cast<float>(Position.Y));
    Moving=FVector2D::DistSquared(Position,PreviousPosition)>.000001;
    PlayerTraversalPose=PlayerTraversalEnabled?AdvanceAuthoredTraversal(PlayerTraversal,PlayerTraversalState,Moving,PlayerGait.Distance):AuthoredWorldSelection{};
    // The cue crosses an actual traveled half-stride, never a wall-clock beat.
    // Use the actual selected facing/head bank, the same travel calibration as
    // its painted walk loop. A blocked step contributes neither phase nor cue.
    const auto Walk=PlayerTraversalEnabled?PlayerTraversalPose:SampleAuthoredLocomotion(WalkContext,static_cast<AuthoredDirection>(Facing),true,Time,PlayerGait.Distance,true,false,Head);
    const double HalfStride=(Walk?AuthoredLocomotionStride(*Walk.Pose.Bank):(Combat.Class==ClassId::Vampire?1.293525f:Combat.Class==ClassId::Werewolf?2.152215f:1.360822f))*.5;
    const double PhaseOrigin=PlayerTraversalEnabled?PlayerTraversalState.OriginDistance:0;
    if(Moving&&HalfStride>0&&std::floor((PlayerGait.Distance-PhaseOrigin)/HalfStride)>std::floor((PreviousGaitDistance-PhaseOrigin)/HalfStride))
        Play(Combat.Class==ClassId::Werewolf?TEXT("footstep_heavy"):TEXT("footstep_stone"),.3f);
    FootstepTime=0;
    Camera=FMath::Vector2DInterpTo(Camera,Position,Delta,6);
    if(Position.X>50.8&&FMath::Abs(Position.Y-18.5)<2.5&&DoorReason().IsEmpty())EnterArea(Area+1);
    if(Area>0&&Position.X<3.2&&FMath::Abs(Position.Y-18.5)<2.5)EnterArea(Area-1);
    // Nearby surviving enemies engage at their rendered patrol position, even
    // when the player is standing still. Walls/bars and the existing arrival,
    // victory and flee grace periods prevent invisible or immediate chains.
    if(Screen!=EDemoScreen::Explore||EncounterCooldown>0||!Flags.Contains(TEXT("riot"))||!Flags.Contains(TEXT("cell_open")))return;
    const Room& CurrentRoom=WorldRooms()[static_cast<size_t>(Area)];
    const Malediction::Encounter* Nearest=nullptr;float BestDistance=1.65f;
    for(const auto& E:CurrentRoom.Encounters) {
        if(Cleared.Contains(U(E.Id)))continue;
        float EX=E.X,EY=E.Y;
        bool Eligible=true;
        if(!E.PersonId.empty())for(const Person& P:CurrentRoom.People)if(P.Id==E.PersonId) {
            Eligible=WorldPersonCanEngage(CurrentRoom,P);
            const WorldActorMotion A=WorldPersonMotion(CurrentRoom,P);EX=A.X;EY=A.Y;break;
        }
        if(!Eligible)continue;
        const float Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(EX,EY)));
        if(Distance<BestDistance&&HasInteractionLine(CurrentRoom,static_cast<float>(Position.X),static_cast<float>(Position.Y),EX,EY,true)) {Nearest=&E;BestDistance=Distance;}
    }
    if(Nearest)Encounter(*Nearest);
}
FString AMaledictionHUD::DoorReason() const
{
    if(Area==0&&!Flags.Contains(TEXT("cell_open")))return Flags.Contains(TEXT("riot"))?TEXT("Take the fallen gaoler's key and unlock your cell."):TEXT("The cellblock is locked. Investigate your cell gate.");
    if(Area==2&&!Flags.Contains(TEXT("service_key")))return TEXT("The armory is locked. Search the journal desk for a service key.");
    if(Area==3&&!Flags.Contains(TEXT("armory_lever")))return TEXT("An iron shutter blocks the gallery. Pull the armory lever.");
    if(Area==4&&!Flags.Contains(TEXT("gallery_key")))return TEXT("The infirmary gate is locked. Find the surgeon's key in the east gallery.");
    if(Area==5&&!Cleared.Contains(TEXT("unbound")))return TEXT("The Unchained stands between you and freedom.");
    return TEXT("");
}
FString AMaledictionHUD::Objective() const
{
    if(!Flags.Contains(TEXT("riot")))return TEXT("Investigate the cell gate");
    if(!Flags.Contains(TEXT("cell_key")))return TEXT("Take the fallen gaoler's key at the bars");
    if(!Flags.Contains(TEXT("cell_open")))return TEXT("Use the key on your cell gate");
    if(Area==0)return TEXT("Explore the cellblock or head east");
    if(Area==1)return TEXT("Reach the infirmary chapel; supplies are optional");
    if(Area==2)return Flags.Contains(TEXT("service_key"))?TEXT("Unlock the eastern armory"):TEXT("Find the service key on the journal desk");
    if(Area==3)return TEXT("Pull the lever to open the gallery shutter");
    if(Area==4)return TEXT("Find the infirmary key; avoid or fight the riot");
    return Cleared.Contains(TEXT("unbound"))?TEXT("Reach the stair to the surface"):TEXT("Confront The Unchained");
}
void AMaledictionHUD::EnterArea(int Next)
{
    if(Next>=6) {StartStoryChapter(7);return;}
    if(Next<0)return;
    bool Forward=Next>Area;Area=Next;Position=FVector2D(Forward?4.5:49.5,18.5);PlayerGait={};Camera=Position;EncounterCooldown=2;Play(TEXT("door_open"));Notify(Area==2?TEXT("Infirmary & Chapel"):U(WorldRooms()[static_cast<size_t>(Area)].Name),4);
    if(Area==5&&!Flags.Contains(TEXT("boss_intro"))) {Flags.Add(TEXT("boss_intro"));Combat.RestoreAtSanctuary();}
    Save(true);
    if(!Flags.Contains(FString::Printf(TEXT("story_room_%d"),Area)))StartStoryChapter(Area);

}
void AMaledictionHUD::Interact()
{
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];
    if(Area==0&&Flags.Contains(TEXT("riot"))&&!Flags.Contains(TEXT("cell_key"))) {
        for(const auto& P:Room.Props)if(P.Id=="cell_key"&&FVector2D::Distance(Position,FVector2D(P.X,P.Y))<=2.15f) {
            Flags.Add(TEXT("cell_key"));Play(TEXT("key_jingle"),.8f);
            Say(TEXT("RUSK'S KEY"),TEXT("You reach beneath the bars and take the brass key from his open hand. It matches your cell lock."),6);Save(true);return;
        }
    }
    TArray<const Prop*> Nearby;
    for(const auto& P:Room.Props)if(P.AtlasCell!=0&&!P.Hint.empty()&&FVector2D::Distance(Position,FVector2D(P.X,P.Y))<2.1f
        &&HasInteractionLine(Room,static_cast<float>(Position.X),static_cast<float>(Position.Y),P.X,P.Y,Flags.Contains(TEXT("cell_open"))))Nearby.Add(&P);
    Nearby.Sort([this](const Prop& A,const Prop& B){return FVector2D::DistSquared(Position,FVector2D(A.X,A.Y))<FVector2D::DistSquared(Position,FVector2D(B.X,B.Y));});
    for(const Prop* Pointer:Nearby)
    {
        const Prop& P=*Pointer;
        FString Id=U(P.Id);
        if(Id==TEXT("cell_key"))continue;
        if(Id==TEXT("riot_gate")) {
            if(!Flags.Contains(TEXT("riot"))) {StartRiot();return;}
            if(!Flags.Contains(TEXT("cell_key"))) {Notify(TEXT("Your lock still holds. Reach for the gaoler's key beside the bars."),6);return;}
            if(!Flags.Contains(TEXT("cell_open"))) {Flags.Add(TEXT("cell_open"));Play(TEXT("door_open"),.7f);Say(TEXT("THE CELL OPENS"),TEXT("The key turns. You pull the iron door aside. The Cold Passage lies east; your confiscated weapon went with the courier."),7);Save(true);return;}
            Say(TEXT("YOUR CELL"),TEXT("The door stands open. You have no reason to remain."));return;
        }
        if(Id==TEXT("corpse_weapon"))
        {if(!Flags.Contains(TEXT("weapon"))) {Flags.Add(TEXT("weapon"));Combat.Unarmed=false;Play(TEXT("ui_click"));Say(TEXT("THE DEAD GAOLER"),TEXT("His hand still grips a key. Beneath his coat you find your ")+U(WeaponName(Combat.Class))+TEXT(". For the first time, the dark feels afraid of you."),8);Notify(U(WeaponName(Combat.Class))+TEXT(" acquired and equipped."),6);Save(true);}else Say(U(P.Name),TEXT("You have taken the only weapon worth carrying."));return;}
        if(Id==TEXT("service_key")) {Flags.Add(Id);Notes.Add(TEXT("ledger"));Play(TEXT("ui_click"));Say(TEXT("THE WARDEN'S LEDGER"),TEXT("'Subject UNBOUND: pain response absent. Human memory persists. Transfer below the infirmary.' A brass service key lies between the pages."),10);Save(true);return;}
        if(Id==TEXT("sanctuary")) {if(!Flags.Contains(TEXT("sanctuary_used"))) {Flags.Add(TEXT("sanctuary_used"));Combat.RestoreAtSanctuary();Play(TEXT("heal"));Notify(TEXT("A quiet vigil. Health and resources restored; your supplies replenished."),7);Save(true);}else Say(TEXT("CANDLE VIGIL"),TEXT("The last of the restorative incense has burned away."));return;}
        if(Id==TEXT("armory_chest")) {if(!Flags.Contains(Id)) {Flags.Add(Id);const int Draughts=GrantSupplies(Combat.HealingDraughts,2),Tonics=GrantSupplies(Combat.ResourceTonics,1);Notify(FString::Printf(TEXT("Armory cache: +%d draughts, +%d tonic, and a secondary weapon. Open inventory to equip."),Draughts,Tonics),8);Save(true);}else Say(TEXT("ARMORY CACHE"),TEXT("The chest is empty. Your new equipment is in the inventory."));return;}
        if(Id==TEXT("armory_lever")) {Flags.Add(Id);Play(TEXT("door_open"));Notify(TEXT("The gallery shutter rises. The riot roars beyond it."),6);Save(true);return;}
        if(Id==TEXT("gallery_key")) {if(!Flags.Contains(Id)) {Flags.Add(Id);const int Draughts=GrantSupplies(Combat.HealingDraughts,1);Notes.Add(TEXT("surgeon"));Notify(FString::Printf(TEXT("Infirmary key acquired. +%d Healing Draught%s"),Draughts,Draughts==0?TEXT(" (supplies full)."):TEXT(".")),6);Say(TEXT("THE SURGEON'S NOTE"),TEXT("'It remembers the sun. It asks why we took its face.' A brass infirmary key lies beside the stained paper."),8);Save(true);}else Say(TEXT("THE SURGEON'S NOTE"),TEXT("'It remembers the sun. It asks why we took its face.' You have already taken the key."),8);return;}
        if(Id==TEXT("boss_exit")) {if(Cleared.Contains(TEXT("unbound")))EnterArea(6);else Notify(DoorReason());return;}
        if(P.AtlasCell==3) {Notes.Add(Id);Say(U(P.Name),U(P.Hint),8);Save(true);return;}
        Say(U(P.Name),U(P.Hint),6);return;
    }
    for(const auto& E:Room.Encounters) if(E.PersonId.empty()&&!Cleared.Contains(U(E.Id))&&FVector2D::Distance(Position,FVector2D(E.X,E.Y))<2.5
        &&HasInteractionLine(Room,static_cast<float>(Position.X),static_cast<float>(Position.Y),E.X,E.Y,Flags.Contains(TEXT("cell_open")))) {Encounter(E);return;}
    const Person* Listener=nullptr;float TalkDistance=2.2f;
    for(const auto& P:Room.People) {
        if(!WorldPersonCanEngage(Room,P))continue;
        const WorldActorMotion A=WorldPersonMotion(Room,P);
        const float Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(A.X,A.Y)));
        if(!Cleared.Contains(U(P.Id))&&Distance<TalkDistance
            &&HasInteractionLine(Room,static_cast<float>(Position.X),static_cast<float>(Position.Y),A.X,A.Y,Flags.Contains(TEXT("cell_open")))) {Listener=&P;TalkDistance=Distance;}
    }
    if(Listener) {Say(U(Listener->Name),U(Listener->Line),8);return;}
    if(Position.X>48&&FMath::Abs(Position.Y-18.5)<3) {if(DoorReason().IsEmpty())EnterArea(Area+1);else Notify(DoorReason());return;}
    Notify(TEXT("Approach a person, a marked object, or a doorway and press E."));
}
void AMaledictionHUD::FightNearest()
{
    if(Screen!=EDemoScreen::Explore)return;
    if(Area==0&&!Flags.Contains(TEXT("cell_open"))) {Notify(TEXT("Your cell is locked. Investigate the gate with E, then take the fallen gaoler's key and unlock it."),6);return;}
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];
    const Malediction::Encounter* Nearest=nullptr;float BestDistance=2.6f;
    for(const auto& Entry:Room.Encounters)
    {
        float EX=Entry.X,EY=Entry.Y;bool Eligible=true;
        if(!Entry.PersonId.empty())for(const Person& P:Room.People)if(P.Id==Entry.PersonId){Eligible=WorldPersonCanEngage(Room,P);const WorldActorMotion A=WorldPersonMotion(Room,P);EX=A.X;EY=A.Y;break;}
        if(!Eligible)continue;
        const float Distance=static_cast<float>(FVector2D::Distance(Position,FVector2D(EX,EY)));
        if(Cleared.Contains(U(Entry.Id))||Distance>=BestDistance
            ||!HasInteractionLine(Room,static_cast<float>(Position.X),static_cast<float>(Position.Y),EX,EY,Flags.Contains(TEXT("cell_open"))))continue;
        Nearest=&Entry;BestDistance=Distance;
    }
    if(Nearest) {Encounter(*Nearest);return;}
    Notify(TEXT("No enemy is within reach. Approach a hostile and press F. E talks to nearby survivors."),6);
}
void AMaledictionHUD::Encounter(const Malediction::Encounter& Entry)
{
    if(Cleared.Contains(U(Entry.Id)))return;
    if(Area==0&&!Flags.Contains(TEXT("cell_open"))) {Notify(TEXT("Your cell is locked. Take the fallen gaoler's key and open it first."));return;}
    const Room& Room=WorldRooms()[static_cast<size_t>(Area)];
    const auto Plan=PlanWorldEngagement(Room,Entry,WorldEngagementSnapshots(Room),
        static_cast<float>(Position.X),static_cast<float>(Position.Y),Flags.Contains(TEXT("cell_open")));
    if(!Plan)return;
    // Capture every position/wound before interrupting any reciprocal duel.
    // Each duel's existing interruption guard makes this a one-shot operation.
    for(const auto& Member:Plan.Members)for(const auto& Person:Room.People)if(Person.Id==Member.PersonId) {
        InterruptWorldSkirmish(Room,Person);break;
    }
    StartWorldEngagement(Entry,Plan);
}
void AMaledictionHUD::StartWorldEngagement(const Malediction::Encounter& Entry,const WorldEngagementPlan& Plan)
{
    if(!Plan)return;
    Combat.Unarmed=!Flags.Contains(TEXT("weapon"));Combat.HasRangedWeapon=Flags.Contains(TEXT("armory_chest"));
    Checkpoint=Combat;ActiveEncounter=U(Entry.Id);ActiveTitle=U(Entry.Title);ActiveWorldEngagement=Plan;
    if(Plan.Ambient&&Plan.Members.size()>1)ActiveTitle+=FString::Printf(TEXT("   (%d allies)"),static_cast<int>(Plan.Members.size()-1));
    Target=0;CombatMenu=0;AnimationIndex=-1;AnimationValuesApplied.Reset();
    Combat.SetDiceChecks(true);Combat.SetInteractiveReactions(true);Combat.SetBossPhases(true);ReactionInputToken=0;ReactionFirstPress=-1;
    BloodHistory.Reset();Combat.BeginBattle(Plan.Kinds,std::find(Plan.Kinds.begin(),Plan.Kinds.end(),EnemyKind::Boss)==Plan.Kinds.end());
    for(size_t I=0;I<ActiveWorldEngagement.Members.size();++I) {
        auto& Member=ActiveWorldEngagement.Members[I];auto& Enemy=Combat.Enemies[I];Enemy.Name=Member.Name;
        if(Member.StartingHealth==0)Member.StartingHealth=WorldEnemyStartingHealth(Member,Enemy.MaxHealth,WorldEnemyMemory);
        Enemy.Health=FMath::Clamp(Member.StartingHealth,1,Enemy.MaxHealth);
    }
    DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);EnemyDisplayHP.Empty();
    for(const auto& Enemy:Combat.Enemies)EnemyDisplayHP.Add(static_cast<float>(Enemy.Health));
    DialogueTime=0;ToastTime=0;SetScreen(EDemoScreen::Combat);Play(TEXT("enemy_sword"),.6f);
    if(Combat.Unarmed)Notify(TEXT("You have no primary weapon. Fists are weak; fangs, claws and innate magic still work. Weapon skills need their equipment."),7);
    BattleBarkTime=-100;BattleBarkCount=0;AddBattleBark(0,false,true);
}
void AMaledictionHUD::Act(ActionId Action,AttackIntent Intent)
{
    if(Screen!=EDemoScreen::Combat||AnimationIndex>=0)return;
    Combat.Unarmed=!Flags.Contains(TEXT("weapon"));
    Combat.HasRangedWeapon=Flags.Contains(TEXT("armory_chest"));
    if(!Combat.CanUse(Action)) {Notify(U(Combat.UnavailableReason(Action)));Play(TEXT("ui_error"));return;}
    if(Target<0||Target>=static_cast<int>(Combat.Enemies.size())||Combat.Enemies[static_cast<size_t>(Target)].Health<=0)Target=Combat.FirstLivingEnemy();
    const int Cost=Combat.ActionCost(Action);
    if(Combat.ResolveAction(Action,Target,Intent)) {
        DodgeTimeline.Reset();DodgeBank=nullptr;DodgeFlight={};DodgeUnavailable.Empty();DodgeReplaysSkipped=0;
        DisplayResource=FMath::Max(0.f,DisplayResource-Cost);
        AnimationIndex=0;AnimationTime=0;CombatMenu=0;Focus=0;AnimationValuesApplied.Reset();
        if(!Combat.LastAnimations.empty())AnimationSound(Combat.LastAnimations.front());else AnimationIndex=-1;
    }
}
void AMaledictionHUD::RecordDodgeInput()
{
    if(Screen!=EDemoScreen::Combat||AnimationIndex<0||!Combat.AwaitingReaction())return;
    const auto& Pending=Combat.PendingProjectile();
    if(Pending.EventIndex!=AnimationIndex||ReactionInputToken==Pending.Token)return;
    const auto& Event=Combat.LastAnimations[static_cast<size_t>(AnimationIndex)];
    if(Event.ReactionToken!=Pending.Token)return;
    const auto Clip=GetCombatClip(Event.Type,AnimationContext(Combat,Event,false),ReducedMotion);
    ReactionInputToken=Pending.Token;
    ReactionFirstPress=(AnimationTime/Clip.Duration-Clip.Release)/(Clip.Impact-Clip.Release);
    if(ReactionFirstPress<Pending.WindowOpen||ReactionFirstPress>Pending.WindowClose)return;
    const CombatAnimationContext PlayerContext{Combat.Class,EnemyKind::Guard,true,false};
    DodgeBank=FindAuthoredDodgeBank(PlayerContext,Combat.Unarmed,Head);
    DodgeUnavailable=TEXT("Exact attached-head/equipment Dodge bank is unavailable");
    if(!DodgeBank)return;
    UTexture2D* Texture=Textures.FindRef(FName(UTF8_TO_TCHAR(DodgeBank->TextureName)));
    if(!Texture||!Texture->GetResource()||!Texture->GetResource()->TextureRHI.IsValid()
        ||Texture->GetSizeX()!=DodgeBank->TextureWidth||Texture->GetSizeY()!=DodgeBank->TextureHeight) {
        DodgeUnavailable=TEXT("Exact Dodge texture is not resident");DodgeBank=nullptr;return;
    }
    DodgeFlight=IncomingProjectileFlight(Event);
    if(!DodgeFlight.Valid()){DodgeUnavailable=TEXT("Standing head or release-palm geometry is unmeasured");DodgeBank=nullptr;return;}
    bool Boss=false;for(const auto& Enemy:Combat.Enemies)Boss|=Enemy.Kind==EnemyKind::Boss;
    const auto Player=MakeCombatActor(MakeCombatStageLayout(Boss),PlayerContext);
    DodgePaintedTop=Player.Foot.Y-DodgeBank->Dodge.MaxSilhouetteHeightFraction*Player.Height;
    if(DodgeFlight.Clearance(DodgePaintedTop)<2) {
        DodgeUnavailable=TEXT("Full projectile bounds do not clear the measured duck silhouette");DodgeBank=nullptr;return;
    }
    float FarLeft=Player.Foot.X;
    for(unsigned I=DodgeBank->Dodge.ClearFirstFrame;I<DodgeBank->Dodge.ClearFirstFrame+DodgeBank->Dodge.ClearFrameCount;++I) {
        const auto& Frame=DodgeBank->Frames[I];
        for(unsigned Patch=0;Patch<AuthoredSourcePatchCount(Frame);++Patch) {
            const auto& Owned=GetAuthoredSourcePatch(Frame,Patch);
            const auto A=AuthoredBodyPoint(Frame,static_cast<float>(Owned.Left),static_cast<float>(Owned.Top),Player.Foot.X,Player.Foot.Y,Player.Height,1,AuthoredCombatMirrored(*DodgeBank));
            const auto B=AuthoredBodyPoint(Frame,static_cast<float>(Owned.Right),static_cast<float>(Owned.Bottom),Player.Foot.X,Player.Foot.Y,Player.Height,1,AuthoredCombatMirrored(*DodgeBank));
            FarLeft=FMath::Min(FarLeft,FMath::Min(A.X,B.X));
        }
    }
    const float Duration=GetCombatClip(AnimationId::Dodge,PlayerContext,false).Duration;
    DodgeFarLeft=FarLeft;
    if(DodgeTimeline.Start(Pending.Token,Time,Clip.Duration*Clip.Impact-AnimationTime,DodgeFlight.PassSeconds(FarLeft),
        Duration,DodgeBank->Dodge.ClearBeginFraction,DodgeBank->Dodge.ClearEndFraction,true)) {DodgeUnavailable.Empty();Play(TEXT("cloth_movement"),.36f);}
    else {DodgeUnavailable=TEXT("Dodge presentation timeline could not start");DodgeBank=nullptr;}
}
Malediction::DodgeProjectileFlight AMaledictionHUD::IncomingProjectileFlight(const AnimationEvent& Event) const
{
    DodgeProjectileFlight Flight;
    if(Event.Actor<0||Event.Actor>=static_cast<int>(Combat.Enemies.size())||Event.Target>=0
        ||(Event.Type!=AnimationId::GuardStone&&Event.Type!=AnimationId::BossStone&&Event.Type!=AnimationId::AcolyteHex))return Flight;
    bool Boss=false;for(const auto& Enemy:Combat.Enemies)Boss|=Enemy.Kind==EnemyKind::Boss;
    const auto Stage=MakeCombatStageLayout(Boss);
    const CombatAnimationContext PlayerContext{Combat.Class,EnemyKind::Guard,true,false};
    const auto Player=MakeCombatActor(Stage,PlayerContext);
    const auto Enemy=MakeCombatActor(Stage,{Combat.Class,Combat.Enemies[static_cast<size_t>(Event.Actor)].Kind,false,false},Event.Actor,static_cast<int>(Combat.Enemies.size()));
    const auto Clip=GetCombatClip(Event.Type,Enemy.Context,ReducedMotion);
    Flight.RadiusX=Event.Type==AnimationId::BossStone?30.f:15.f;Flight.RadiusY=Flight.RadiusX*.808f;
    if(Event.Type==AnimationId::AcolyteHex)if(const auto* Rect=FindVisualTextureRect("combat_effects_atlas",0))
        Flight.RadiusY=Flight.RadiusX*Rect->Height()/Rect->Width();
    Flight.FlightSeconds=Clip.Duration*(Clip.Impact-Clip.Release);
    Flight.FromX=Enemy.Foot.X;Flight.FromY=Enemy.Foot.Y-Enemy.Height*.72f;
    Flight.ContactX=Player.Foot.X+Player.Height*.08f;Flight.ContactY=Player.Foot.Y-Player.Height*.88f;
    const auto Standing=SampleAuthoredLocomotion(PlayerContext,AuthoredDirection::East,false,0,-1,Combat.Unarmed,false,Head);
    const auto* Attack=FindAuthoredBank(Event.Type,Enemy.Context,false,0);
    if(!Standing.Pose||!Attack)return Flight;
    const auto& HeadRect=Standing.Pose.Frame->Appearance.Head;
    const float MidY=(HeadRect.Top+HeadRect.Bottom)*.5f;
    const auto Left=AuthoredBodyPoint(*Standing.Pose.Frame,static_cast<float>(HeadRect.Left),MidY,Player.Foot.X,Player.Foot.Y,Player.Height,1,Standing.Mirrored);
    const auto Right=AuthoredBodyPoint(*Standing.Pose.Frame,static_cast<float>(HeadRect.Right),MidY,Player.Foot.X,Player.Foot.Y,Player.Height,1,Standing.Mirrored);
    Flight.ContactX=FMath::Max(Left.X,Right.X);Flight.ContactY=(Left.Y+Right.Y)*.5f;
    Flight.WoundX=Flight.ContactX;Flight.WoundY=Flight.ContactY;
    const auto Release=SelectAuthoredFrame(*Attack,Clip.Release);
    const auto& F=*Release.Frame;
    if(!F.HasWeaponContact)return Flight;
    const auto Palm=AuthoredBodyPoint(F,F.WeaponContact.X,F.WeaponContact.Y,Enemy.Foot.X,Enemy.Foot.Y,Enemy.Height,1,AuthoredCombatMirrored(*Attack));
    Flight.FromX=Palm.X;Flight.FromY=Palm.Y;
    const auto* Surface=FindStandingHeadContact(AuthoredBankKey(*Standing.Pose.Bank),Standing.Pose.Bank->TextureName,Standing.Pose.Index,
        Player.Height,Flight.RadiusX,Flight.RadiusY,Standing.Mirrored);
    Flight.Measured=Surface&&Standing.Pose.Bank->HeadVariant==Head&&AuthoredRetainsSourceHead(*Standing.Pose.Bank,Head)
        &&HeadRect.Right>HeadRect.Left&&HeadRect.Bottom>HeadRect.Top;
    if(Surface) {
        Flight.ContactX=Player.Foot.X+Surface->FrontXFraction*Player.Height;
        Flight.ContactY=Player.Foot.Y-Surface->CenterYFraction*Player.Height;
        Flight.WoundX=Player.Foot.X+Surface->WoundXFraction*Player.Height;
        Flight.WoundY=Player.Foot.Y-Surface->WoundYFraction*Player.Height;
    }
    return Flight;
}
float AMaledictionHUD::AnimationDuration(const AnimationEvent& E) const
{
    return GetCombatClip(E.Type,AnimationContext(Combat,E,Flags.Contains(TEXT("ranged"))),ReducedMotion).Duration;
}
void AMaledictionHUD::ApplyAnimationValue(int Index)
{
    if(Index<0||Index>=static_cast<int>(Combat.LastAnimations.size())||AnimationValuesApplied.Contains(Index))return;
    AnimationValuesApplied.Add(Index);
    const auto& E=Combat.LastAnimations[static_cast<size_t>(Index)];
    if(E.Type==AnimationId::Hurt||E.Type==AnimationId::Bleed) {
        if(E.Target<0)DisplayHP=FMath::Max(0.f,DisplayHP-E.Amount);
        else if(EnemyDisplayHP.IsValidIndex(E.Target))EnemyDisplayHP[E.Target]=FMath::Max(0.f,EnemyDisplayHP[E.Target]-E.Amount);
    }
    if(E.Type==AnimationId::Heal)DisplayHP=FMath::Min(static_cast<float>(Combat.Player.MaxHealth),DisplayHP+E.Amount);
    if(E.Type==AnimationId::Resource)DisplayResource=FMath::Min(static_cast<float>(Combat.Player.MaxResource),DisplayResource+E.Amount);
    if(E.Type==AnimationId::LevelUp) {DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);}
}
void AMaledictionHUD::AnimationSound(const AnimationEvent& E)
{
    // Value-only queue entries may already have been presented at their source
    // action's impact. The index set prevents a second health/resource change.
    if(E.Type==AnimationId::Hurt||E.Type==AnimationId::Bleed||E.Type==AnimationId::Heal
        ||E.Type==AnimationId::Resource||E.Type==AnimationId::LevelUp)ApplyAnimationValue(AnimationIndex);
    if(IsAttackAnimation(E.Type)||E.Type==AnimationId::Drink||E.Type==AnimationId::Defend||E.Type==AnimationId::Flee)
        Play(TEXT("cloth_movement"),.22f);
    if(E.Type==AnimationId::Drink)Play(TEXT("bottle_cork"),.60f);
    if(E.Actor<0&&IsAttackAnimation(E.Type))
        Play(SelectedClass==0?TEXT("vampire_exertion"):SelectedClass==1?TEXT("werewolf_exertion"):TEXT("necromancer_exertion"),.4f);
    if(E.Actor>=0&&E.Actor<static_cast<int>(Combat.Enemies.size())&&Combat.Enemies[static_cast<size_t>(E.Actor)].Kind==EnemyKind::Boss
        &&(IsAttackAnimation(E.Type)||E.Type==AnimationId::BossEnrage))Play(TEXT("boss_grunt"),.4f);
    if(E.Actor>=0&&(IsAttackAnimation(E.Type)||E.Type==AnimationId::BossWindup||E.Type==AnimationId::BossEnrage))AddBattleBark(E.Actor);
    switch(E.Type)
    {
    case AnimationId::BossWindup:Play(TEXT("boss_magic"),.65f);break;
    case AnimationId::BossEnrage:Play(TEXT("monster_roar"),.65f);break;
    case AnimationId::Stunned:Play(TEXT("deathly_shackle"),.35f);break;
    case AnimationId::LevelUp:Play(TEXT("level_up"),.65f);break;
    case AnimationId::Victory:Play(TEXT("victory"),.65f);break;
    case AnimationId::Bleed:Play(TEXT("blood_hit"),.3f);break;
    default:break;
    }
}
void AMaledictionHUD::AddBattleBark(int Actor,bool Hurt,bool Opening)
{
    if(Screen!=EDemoScreen::Combat||(!Opening&&Time-BattleBarkTime<6.f))return;
    if(Actor<0)
    {
        if(!Hurt||Combat.Player.Health<=0)return;
        const TCHAR* Retort=Combat.Class==ClassId::Vampire?TEXT("You will regret spilling that."):
            Combat.Class==ClassId::Werewolf?TEXT("Is that all?"):TEXT("Pain has never silenced me.");
        Say(CharacterName,Retort,4.5f);
    }
    else
    {
        if(Actor>=static_cast<int>(Combat.Enemies.size()))return;
        const Fighter& Enemy=Combat.Enemies[static_cast<size_t>(Actor)];
        if(Hurt&&Enemy.Health<=0)return;
        const CombatDialogueLine Line=EnemyCombatLine(Enemy.Kind,Hurt,Opening,Combat.Round+BattleBarkCount);
        FString Text=U(Line.Text);
        if(Opening)Text+=TEXT("\n")+CharacterName+TEXT(": ")+U(PlayerCombatResponse(Combat.Class,Combat.Unarmed));
        Say(U(Line.Speaker),Text,Opening?6.f:4.5f);
        if(Line.Cue&&Line.Cue[0])Play(U(Line.Cue),.85f,true);
    }
    BattleBarkTime=Time;++BattleBarkCount;
}
void AMaledictionHUD::AnimationPhaseSound(const AnimationEvent& E,bool Impact)
{
    if(!IsAttackAnimation(E.Type))
    {
        if(E.Type==AnimationId::Drink)Play(Impact?TEXT("heal"):TEXT("rum_drink"),.65f);
        if(E.Type==AnimationId::Flee&&!Impact)Play(TEXT("footstep_stone"),.45f);
        return;
    }
    if(E.Type==AnimationId::GuardStone||E.Type==AnimationId::BossStone) {
        if(Impact&&E.ReactionToken)for(const auto& Outcome:Combat.LastAnimations)
            if(Outcome.Type==AnimationId::Dodge&&Outcome.ReactionToken==E.ReactionToken){Play(TEXT("attack_whoosh"),.35f);return;}
        Play(Impact?TEXT("stone_impact"):TEXT("stone_throw"),.65f);return;
    }
    const CombatAnimationContext Context=AnimationContext(Combat,E,Flags.Contains(TEXT("ranged")));
    const bool Physical=IsMeleeAnimation(E.Type,Context)||E.Type==AnimationId::BossSlam;
    int ContactDamage=0;
    if(Impact)for(int I=AnimationIndex+1;I<static_cast<int>(Combat.LastAnimations.size());++I)
    {
        const auto& Value=Combat.LastAnimations[static_cast<size_t>(I)];
        if(IsAttackAnimation(Value.Type)||Value.Type==AnimationId::BossWindup||Value.Type==AnimationId::BossEnrage
            ||Value.Type==AnimationId::Victory||Value.Type==AnimationId::LevelUp)break;
        if(Value.Type==AnimationId::Hurt&&Value.Actor==E.Actor&&Value.Target==E.Target&&Value.Action==E.Action)ContactDamage+=Value.Amount;
    }
    if(Impact&&ContactDamage>0)AddBattleBark(E.Target,true);
    // Bow and crossbow are physical projectiles. Their flight/contact cues
    // must not inherit the necromancer's soul launch and magical impact.
    if(Context.Ranged&&Combat.Class!=ClassId::Necromancer) {
        if(!Impact)Play(Combat.Class==ClassId::Vampire?TEXT("bow_release"):TEXT("crossbow_release"),.65f);
        else {Play(Combat.Class==ClassId::Vampire?TEXT("arrow_impact"):TEXT("bolt_impact"),.65f);if(ContactDamage>0)Play(TEXT("blood_hit"),.22f);}
        return;
    }
    if(!Impact&&Physical) {Play(TEXT("attack_whoosh"),.5f);return;}
    if(Impact&&!Physical) {Play(TEXT("magic_impact"),.48f);if(ContactDamage>0)Play(TEXT("blood_hit"),.22f);return;}
    FString Sound;
    switch(E.Type) {
        case AnimationId::DaggerSlash:Sound=TEXT("vampire_slash");break;
        case AnimationId::UnarmedStrike:Sound=TEXT("fist_hit");break;
        case AnimationId::VampireBite:case AnimationId::SavageBite:Sound=TEXT("bite");break;
        case AnimationId::BloodProjectile:Sound=TEXT("blood_lance");break;
        case AnimationId::LifeSiphon:case AnimationId::GraveDrain:Sound=TEXT("blood_drain");break;
        case AnimationId::WolfScratch:Sound=TEXT("claw_slash");break;
        case AnimationId::AxeChop:case AnimationId::RendingCleave:Sound=TEXT("werewolf_rend");break;
        case AnimationId::SoulBolt:Sound=TEXT("soul_bolt");break;
        case AnimationId::SoulShackle:Sound=TEXT("deathly_shackle");break;
        case AnimationId::NightsVerdict:Sound=TEXT("raise_dead");break;
        case AnimationId::StaffStrike:case AnimationId::GuardBaton:case AnimationId::PrisonerShiv:Sound=TEXT("enemy_sword");break;
        case AnimationId::InfectedLunge:case AnimationId::UndeadClaw:Sound=TEXT("claw_slash");break;
        case AnimationId::AcolyteHex:Sound=TEXT("necromancer_hex");break;
        case AnimationId::BossSlam:case AnimationId::BossFist:Sound=TEXT("boss_stomp");break;
        default:break;
    }
    if(Context.Ranged)Sound=TEXT("soul_bolt");
    float ContactGain=.62f;
    if(E.Type==AnimationId::VampireBite||E.Type==AnimationId::SavageBite)ContactGain=.58f;
    else if(E.Type==AnimationId::UnarmedStrike||E.Type==AnimationId::DaggerSlash||E.Type==AnimationId::GuardBaton||E.Type==AnimationId::PrisonerShiv||E.Type==AnimationId::StaffStrike)ContactGain=.60f;
    else if(E.Type==AnimationId::WolfScratch||E.Type==AnimationId::InfectedLunge||E.Type==AnimationId::UndeadClaw)ContactGain=.64f;
    if(!Sound.IsEmpty())Play(Sound,Physical?ContactGain:.55f);
    if(Impact&&Physical&&ContactDamage>0)Play(TEXT("blood_hit"),.3f);
}
void AMaledictionHUD::FinishBattle()
{
    DialogueTime=0;
    if(Combat.Won()) {
        if(!RecordWorldSkirmishBattle()) {Notify(TEXT("Encounter state could not be committed. Your previous save is unchanged."),8);return;}
        Cleared.Add(ActiveEncounter);
        SetScreen(EDemoScreen::Explore);
        if(ActiveEncounter==TEXT("unbound")) {Say(TEXT("THE UNCHAINED FALLS"),TEXT("The monster is still. Beyond the shattered iron gate, the stairway breathes cold morning air."),9);}
        else {const int Draughts=GrantSupplies(Combat.HealingDraughts,1);Notify(FString::Printf(TEXT("Victory   +%d XP   +%d Healing Draught%s   Level %d"),Combat.LastXPReward,Draughts,Draughts==0?TEXT(" (supplies full)"):TEXT(""),Combat.Player.Level),7);}
        EncounterCooldown=3;Save(true);
    } else if(Combat.Fled()) {
        if(!RecordWorldSkirmishBattle()) {Notify(TEXT("Encounter state could not be committed. Your previous save is unchanged."),8);return;}
        SetScreen(EDemoScreen::Explore);EncounterCooldown=5;
        for(const FVector2D Offset:{FVector2D(-1.5,0),FVector2D(1.5,0),FVector2D(0,-1.5),FVector2D(0,1.5)})
        {
            // Retreat follows a clear floor segment. Testing only the endpoint
            // allowed a 1.5-tile escape to jump through a thin wall or bars.
            bool Clear=true;
            for(int Step=1;Step<=10;++Step)
            {
                const FVector2D Sample=Position+Offset*(static_cast<double>(Step)/10.0);
                if(!Walkable(static_cast<float>(Sample.X),static_cast<float>(Sample.Y))) {Clear=false;break;}
            }
            if(Clear) {Position+=Offset;break;}
        }
        Notify(TEXT("You escaped. The enemy remains in the prison."));
        Save(true); // Retreat preserves every represented defeat and survivor, not only skirmish leaders.
    }
    else SetScreen(EDemoScreen::Defeat);
}
void AMaledictionHUD::RetryBattle()
{
    Combat=Checkpoint;Combat.RestoreAtSanctuary();SetScreen(EDemoScreen::Explore);EncounterCooldown=3;
    for(const auto& E:WorldRooms()[static_cast<size_t>(Area)].Encounters)if(U(E.Id)==ActiveEncounter) {StartWorldEngagement(E,ActiveWorldEngagement);break;}
}
UAudioComponent* AMaledictionHUD::Play(const FString& Name,float Volume,bool IsVoice)
{
    const FName Cue(*Name);
    USoundWave* Sound=Sounds.FindRef(Cue);if(!Sound)return nullptr;
    const bool UI=Name.StartsWith(TEXT("ui_"));
    const bool Step=Name.StartsWith(TEXT("footstep_"));
    const bool Exertion=Name.EndsWith(TEXT("_exertion"))||Name==TEXT("boss_grunt");
    const FoleyCue PriorityFoley=Name==TEXT("stone_throw")?FoleyCue::StoneThrow:
        Name==TEXT("stone_impact")?FoleyCue::StoneImpact:Name==TEXT("wall_collapse")?FoleyCue::WallCollapse:FoleyCue::General;
    const auto FoleyPolicy=FoleyProfile(PriorityFoley);
    const bool Contact=Screen==EDemoScreen::Combat&&!IsVoice&&(
        Name==TEXT("fist_hit")||Name==TEXT("enemy_sword")||Name==TEXT("vampire_slash")||
        Name==TEXT("werewolf_rend")||Name==TEXT("claw_slash")||Name==TEXT("bite")||
        Name==TEXT("boss_stomp")||Name==TEXT("blood_hit")||Name==TEXT("magic_impact")||
        Name==TEXT("arrow_impact")||Name==TEXT("bolt_impact")||Name==TEXT("stone_impact"));
    const float Interval=Step?.28f:UI?.09f:Exertion?.48f:.12f;
    if(const float* Last=LastSoundTime.Find(Cue))if(Time-*Last<Interval)return nullptr;
    LastSoundTime.Add(Cue,Time);
    const double AudioNow=FPlatformTime::Seconds();
    LastSoundMonotonic.Add(Cue,AudioNow);
    Volume=FMath::Clamp(Volume,0.f,1.f);
    if(IsVoice)
    {
        if(Voice){Voice->Stop();Voice->DestroyComponent();Voice=nullptr;}
        VoiceCueGain=1.70f*Volume;
        if(VoiceVolume>0)Voice=UGameplayStatics::SpawnSound2D(this,Sound,VoiceCueGain*VoiceVolume,1,0,nullptr,false,false);
        return Voice;
    }
    else
    {
        Effects.RemoveAll([this](const TObjectPtr<UAudioComponent>& FX){
            if(!IsValid(FX)){EffectCueGains.Remove(FX.Get());EffectFoleyProfiles.Remove(FX.Get());return true;}
            if(!FX->IsPlaying()){EffectCueGains.Remove(FX.Get());EffectFoleyProfiles.Remove(FX.Get());FX->DestroyComponent();return true;}return false;
        });
        // Bound rapid UI, skipped cutscene and reduced-motion effect overlap.
        while(Effects.Num()>=3)
        {
            // Do not let a UI click or another short effect cut off the finite
            // stone/collapse cue we are trying to make audible. Keep a hard cap.
            int Evict=INDEX_NONE;
            for(int I=0;I<Effects.Num();++I) {
                const auto* Playing=EffectFoleyProfiles.Find(Effects[I].Get());
                if(!Playing||!Playing->Protected(AudioNow)){Evict=I;break;}
            }
            if(Evict==INDEX_NONE){if(Effects.Num()<6)break;Evict=0;}
            if(IsValid(Effects[Evict])){EffectCueGains.Remove(Effects[Evict].Get());EffectFoleyProfiles.Remove(Effects[Evict].Get());Effects[Evict]->Stop();Effects[Evict]->DestroyComponent();}
            Effects.RemoveAt(Evict);
        }
        float CueGain=Exertion?.45f:Step?.65f:1.f;
        if(Name==TEXT("monster_roar")||Name==TEXT("chain_break"))CueGain=.75f;
        // Contact and priority Foley use their own gain; footsteps, UI and
        // ambience retain their established levels and the user's sliders.
        const float BaseGain=Volume*(PriorityFoley!=FoleyCue::General?FoleyPolicy.BaseGain:Contact?1.90f:.55f)*CueGain;
        const FoleyPlayback Playback{PriorityFoley,AudioNow,Sound->Duration};
        const float VoiceFloor=PriorityFoley!=FoleyCue::General?Playback.MinimumVoiceGain(AudioNow):Contact?.90f:.45f;
        const float Gain=BaseGain*SFXVolume*(Voice&&Voice->IsPlaying()?VoiceFloor:1.f);
        if(Gain>0)if(UAudioComponent* FX=UGameplayStatics::SpawnSound2D(this,Sound,Gain,1,0,nullptr,false,false))
        {
            if(Contact)FX->ComponentTags.Add(FName(TEXT("CombatContact")));
            Effects.Add(FX);EffectCueGains.Add(FX,BaseGain);
            if(PriorityFoley!=FoleyCue::General){EffectFoleyProfiles.Add(FX,Playback);FoleyMusicDuck.Trigger(PriorityFoley,AudioNow);}
            return FX;
        }
    }
    return nullptr;
}
void AMaledictionHUD::SetMusic(const FString& Name)
{
    if(MusicName==Name)return;MusicName=Name;
    // Only one outgoing track may survive a transition, even during fixtures.
    if(PreviousMusic){PreviousMusic->Stop();PreviousMusic->DestroyComponent();PreviousMusic=nullptr;}
    PreviousMusic=Music;Music=nullptr;
    if(PreviousMusic)PreviousMusic->FadeOut(.35f,0);
    CurrentMusicGain=0;
    if(USoundWave* Sound=Sounds.FindRef(FName(*Name)))
    {
        Music=UGameplayStatics::SpawnSound2D(this,Sound,0,1,0,nullptr,false,false);
        if(Music)Music->FadeIn(.65f,1.f);
    }
}
void AMaledictionHUD::UpdateMix()
{
    // Audio plays in real time even when gameplay is paused or slowed for an
    // animation capture. The mix must not stretch a short transient for20x.
    const double AudioNow=FPlatformTime::Seconds();
    const float Delta=LastAudioMixRealtime>0?static_cast<float>(FMath::Clamp(AudioNow-LastAudioMixRealtime,0.0,.1)):.016f;
    LastAudioMixRealtime=AudioNow;
    const bool Speaking=Voice&&Voice->IsPlaying();
    CurrentEffectsDucking=FMath::FInterpTo(CurrentEffectsDucking,Speaking?.45f:1.f,Delta,Speaking?12.f:4.f);
    CurrentMusicGain=FMath::FInterpTo(CurrentMusicGain,MusicVolume*(Speaking?.22f:.60f),Delta,Speaking?10.f:3.f);
    const bool InPrison=Screen!=EDemoScreen::Main&&Screen!=EDemoScreen::Creation&&Screen!=EDemoScreen::Ending;
    CurrentAmbienceGain=FMath::FInterpTo(CurrentAmbienceGain,InPrison?SFXVolume*(Speaking?.06f:.16f):0.f,Delta,4.f);
    if(Music)Music->SetVolumeMultiplier(CurrentMusicGain*FoleyMusicDuck.Sample(AudioNow));
    if(Ambience)Ambience->SetVolumeMultiplier(CurrentAmbienceGain);
    if(Voice)Voice->SetVolumeMultiplier(VoiceVolume*VoiceCueGain);
    if(PreviousMusic&&!PreviousMusic->IsPlaying()){PreviousMusic->DestroyComponent();PreviousMusic=nullptr;}
    Effects.RemoveAll([this,AudioNow](const TObjectPtr<UAudioComponent>& FX){
        if(!IsValid(FX)){EffectCueGains.Remove(FX.Get());EffectFoleyProfiles.Remove(FX.Get());return true;}
        if(!FX->IsPlaying()){EffectCueGains.Remove(FX.Get());EffectFoleyProfiles.Remove(FX.Get());FX->DestroyComponent();return true;}
        const auto* Playing=EffectFoleyProfiles.Find(FX.Get());
        const float Minimum=Playing?Playing->MinimumVoiceGain(AudioNow):FX->ComponentTags.Contains(FName(TEXT("CombatContact")))?.90f:0.f;
        const float Duck=FMath::Max(Minimum,CurrentEffectsDucking);
        FX->SetVolumeMultiplier(EffectCueGains.FindRef(FX.Get())*SFXVolume*Duck);return false;
    });
}
void AMaledictionHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    SmokeEndCaptureBinding();
    auto Stop=[](UAudioComponent* Component){if(IsValid(Component)){Component->Stop();Component->DestroyComponent();}};
    Stop(Music);Stop(PreviousMusic);Stop(Ambience);Stop(Voice);
    for(UAudioComponent* FX:Effects)Stop(FX);
    Effects.Empty();EffectCueGains.Empty();EffectFoleyProfiles.Empty();FoleyMusicDuck.Reset();LastAudioMixRealtime=0;
    LastSoundTime.Empty();LastSoundMonotonic.Empty();Music=nullptr;PreviousMusic=nullptr;Ambience=nullptr;Voice=nullptr;
    Super::EndPlay(EndPlayReason);
}
