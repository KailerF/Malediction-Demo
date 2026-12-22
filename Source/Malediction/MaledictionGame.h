#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "CombatModel.h"
#include "CombatAnimation.h"
#include "CombatBlood.h"
#include "WorldModel.h"
#include "WorldEngagement.h"
#include "WorldAnimation.h"
#include "AuthoredAnimation.h"
#include "StorySequence.h"
#include "AudioMixPolicy.h"
#include "DodgePresentation.h"
#include "MaledictionGame.generated.h"

class UTexture2D;
class UFont;
class USoundWave;
class UAudioComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class FJsonObject;
class FJsonValue;
namespace Malediction {struct CombatHeldPose;struct CombatHeldItem;struct AuthoredSelection;struct AuthoredBank;}

UCLASS()
class AMaledictionGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AMaledictionGameMode();
};

UCLASS()
class AMaledictionController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
};

enum class EDemoScreen { Main, Creation, Intro, Explore, Combat, Pause, Inventory, Journal, Settings, Ending, Defeat };
struct FDemoButton { FString Id; FVector2D Pos, Size; bool Enabled = true; };
struct FDemoCue { float At; FString Voice, Text; };
struct FDemoTextDraw {FString Text;float X=0,Y=0,Width=0,Height=0;};
struct FCombatForecastRenderWitness {
    uint64 DrawFrame=MAX_uint64;
    int Action=-1,Target=-1,CaptureText=0;
    bool Ready=false,Concrete=false,Visible=false;
    FString Text,Heading,Description,Caption,CaptionSource,EventCaption;
    Malediction::ActionForecast Values;
    TArray<FDemoTextDraw> ForecastLines,CaptionLines,DescriptionLines,TargetLines;
};
struct FCombatRenderWitness {
    bool ConcurrentDodge=false,DodgeClear=false,DodgeRecovering=false,DodgeMeasured=false,DodgeZeroDeformation=false,DodgeRetainedHead=false;
    FString DodgeBank,DodgeUnavailable;
    uint64 DodgeToken=0;
    int DodgeFrame=-1,DodgeHead=-1,DodgeBodyTriangles=0,DodgeHeadTriangles=0,DodgeReplaysSkipped=0;
    float DodgeProgress=0,DodgeFootX=0,DodgeFootY=0,DodgeHeight=0,DodgePaintedTop=0,DodgeClearance=0,DodgeFarLeft=0;
    float ProjectileCenterX=0,ProjectileCenterY=0,ProjectileRadiusX=0,ProjectileRadiusY=0,ProjectileFlight=0;
    int Cell=0,NextCell=0,TriangleCount=0,BloodParticleCount=0,BloodStainCount=0,HistoricalBloodStains=0;
    float PoseBlend=0,Travel=0,HandX=0,HandY=0,HeadX=0,HeadY=0,ImpactPulse=0;
    Malediction::CombatAnimationPhase Phase=Malediction::CombatAnimationPhase::Idle;
    Malediction::AnimationId Type=Malediction::AnimationId::Hurt;
    int Actor=-1,PresentedActor=-1,EventIndex=-1;
    float EventTime=0,Progress=0;
    bool PaintedFist=false;
    float PaintedFistX=0,PaintedFistY=0,FistTargetX=0,FistTargetY=0;
    bool BossArena=false,PaintedContact=false;
    int Target=-1;
    float PlayerHeight=0,OrdinaryHeight=0,BossHeight=0,MaterialX=0,MaterialY=0,ContactTargetX=0,ContactTargetY=0;
    float GroundContactX=0,GroundContactY=0; // Distinct from the victim torso wound.
    float TargetFootX=0,TargetFootY=0,TargetHeight=0,AttackScale=1,TargetScale=1;
    float EffectFromX=0,EffectFromY=0,EffectToX=0,EffectToY=0,BloodOriginX=0,BloodOriginY=0,BloodGroundY=0;
    bool HeldItem=false,HeldPose=false;
    int HeldKind=0,HeldCell=0,HeldTriangles=0;
    FString HeldBodyAtlas;
    float HeldGripX=0,HeldGripY=0,HeldTipX=0,HeldTipY=0,HeldSupportX=0,HeldSupportY=0;
    float HeldHandX=0,HeldHandY=0,HeldMouthX=0,HeldMouthY=0,HeldRaise=0,HeldDraw=0;
    float HeldLaunchX=0,HeldLaunchY=0,HeldSupportHandX=0,HeldSupportHandY=0;
    bool Authored=false,AuthoredZeroDeformation=false,AuthoredZeroBlend=false,AuthoredRetainedHead=false,AuthoredWeaponContact=false,AuthoredMirrored=false;
    FString AuthoredTexture,AuthoredBankName;
    int AuthoredFrameIndex=-1,AuthoredBodyTriangles=0,AuthoredHeadTriangles=0;
    float AuthoredSelectedStart=0,AuthoredSelectedEnd=0,AuthoredWeaponX=0,AuthoredWeaponY=0,AuthoredNeckX=0,AuthoredNeckY=0;
    float AuthoredFootX=0,AuthoredFootY=0,AuthoredHeight=0,AuthoredHeadJointX=0,AuthoredHeadJointY=0;
    bool AuthoredDrink=false,AuthoredDrinkContact=false,AuthoredDrinkLipVisible=false,AuthoredDrinkBottleVisible=false;
    float AuthoredDrinkMouthX=0,AuthoredDrinkMouthY=0,AuthoredDrinkGripX=0,AuthoredDrinkGripY=0,AuthoredDrinkLipX=0,AuthoredDrinkLipY=0;
    float AuthoredDrinkBottleLeft=0,AuthoredDrinkBottleTop=0,AuthoredDrinkBottleRight=0,AuthoredDrinkBottleBottom=0,AuthoredDrinkHeadHeight=0;
    bool AuthoredMaterial=false,AuthoredUntintedCalibration=false;
    int AuthoredHeadVariant=0,AuthoredBankHeadVariant=-1,AuthoredTone=0,AuthoredCloth=0;
    FLinearColor AuthoredSkinTint=FLinearColor::White,AuthoredClothTint=FLinearColor::White,AuthoredTint=FLinearColor::White;
    float AuthoredCanvasOutputSRGB=0;
    bool AuthoredHeadMaterial=false,AuthoredFurCanonical=false,AuthoredHeadFurCanonical=false;
    FLinearColor AuthoredHeadSkinTint=FLinearColor::White,AuthoredHeadClothTint=FLinearColor::White,AuthoredFurChroma=FLinearColor::White;
    float AuthoredFurBrightness=1,AuthoredFurSourceFamilyGain=1,AuthoredHeadFurSourceFamilyGain=1;
    FString AuthoredFurMaskTexture;
    bool AuthoredFurMaskEnabled=false;
    FString AuthoredClothMaskTexture;
    bool AuthoredClothMaskEnabled=false;
};
struct FActorRenderWitness {
    FString Id,State,Sheet,AuthoredBankName;
    int Kind=0,Cell=0,Triangles=0;
    bool Player=false,Moving=false,Textured=false,Visible=false;
    float Speed=0,LeftKneeX=0,LeftKneeY=0,RightKneeX=0,RightKneeY=0;
    float WorldX=0,WorldY=0,ScreenX=0,ScreenY=0;
    float LeftFootX=0,LeftFootY=0,RightFootX=0,RightFootY=0,HandX=0,HandY=0,RearHandX=0,RearHandY=0,HeadX=0,HeadY=0;
    bool Authored=false,AuthoredZeroDeformation=false,AuthoredZeroBlend=false,AuthoredRetainedHead=false,MeasuredLandmarksAvailable=false,AuthoredMirrored=false;
    int AuthoredBodyTriangles=0,AuthoredHeadTriangles=0,AuthoredPurpose=0,AuthoredDirection=-1,AuthoredWorldAction=0;
    float AuthoredProgress=0,AuthoredSelectedStart=0,AuthoredSelectedEnd=0,AuthoredHeight=0,AuthoredNeckX=0,AuthoredNeckY=0,AuthoredHeadJointX=0,AuthoredHeadJointY=0;
    bool AuthoredMaterial=false;
    int AuthoredHeadVariant=0,AuthoredBankHeadVariant=-1,AuthoredTone=0,AuthoredCloth=0;
    FLinearColor AuthoredTint=FLinearColor::White,AuthoredSkinTint=FLinearColor::White,AuthoredClothTint=FLinearColor::White;
    float AuthoredCanvasOutputSRGB=0;
    bool AuthoredHeadMaterial=false,AuthoredFurCanonical=false,AuthoredHeadFurCanonical=false;
    FLinearColor AuthoredHeadSkinTint=FLinearColor::White,AuthoredHeadClothTint=FLinearColor::White,AuthoredFurChroma=FLinearColor::White;
    float AuthoredFurBrightness=1,AuthoredFurSourceFamilyGain=1,AuthoredHeadFurSourceFamilyGain=1;
    FString AuthoredFurMaskTexture;
    bool AuthoredFurMaskEnabled=false;
    FString AuthoredClothMaskTexture;
    bool AuthoredClothMaskEnabled=false;
};

UCLASS()
class AMaledictionHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void DrawHUD() override;
    void Key(FKey Key);
    void Click(float X, float Y);

private:
    UPROPERTY() TMap<FName, TObjectPtr<UTexture2D>> Textures;
    UPROPERTY() TMap<FName, TObjectPtr<USoundWave>> Sounds;
    UPROPERTY() TObjectPtr<UMaterialInterface> AppearanceMaterial;
    UPROPERTY() TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> AppearanceMaterials;
    UPROPERTY() TObjectPtr<UFont> TitleFont;
    UPROPERTY() TObjectPtr<UFont> BodyFont;
    UPROPERTY() TObjectPtr<UFont> HeadingFont;
    UPROPERTY() TObjectPtr<UAudioComponent> Music;
    UPROPERTY() TObjectPtr<UAudioComponent> PreviousMusic;
    UPROPERTY() TObjectPtr<UAudioComponent> Ambience;
    UPROPERTY() TObjectPtr<UAudioComponent> Voice;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Effects;
    TMap<FName, float> LastSoundTime;
    TMap<FName, double> LastSoundMonotonic;
    TMap<UAudioComponent*, float> EffectCueGains;
    TMap<UAudioComponent*, Malediction::FoleyPlayback> EffectFoleyProfiles;
    Malediction::FoleyMusicEnvelope FoleyMusicDuck;
    double LastAudioMixRealtime=0;
    float CurrentMusicGain = 0, CurrentAmbienceGain = 0, CurrentEffectsDucking = 1, VoiceCueGain = 1.70f;
    EDemoScreen Screen = EDemoScreen::Main, ReturnScreen = EDemoScreen::Main;
    Malediction::CombatModel Combat;
    Malediction::CombatModel Checkpoint;
    int Area = 0, SelectedClass = 0, Facing = 0, Target = 0, CombatMenu = 0, Focus = 0;
    int Accent = 0, Build = 1, Complexion = 0, Eye = 0, Head = 0, CueIndex = -1;
    int CreationHeads[3] = {0,0,0}, CreationTones[3] = {0,0,0}, CreationCloths[3] = {0,0,0};
    FVector2D Position = FVector2D(9.5,9.5), Camera;
    Malediction::WorldGaitState PlayerGait;
    Malediction::AuthoredTraversalState PlayerTraversalState;
    Malediction::AuthoredTraversalDecision PlayerTraversal;
    Malediction::AuthoredWorldSelection PlayerTraversalPose;
    bool PlayerTraversalEnabled = false;
    FVector2D LastUIMouse;
    bool HaveUIMouse = false, MouseNavigation = false;
    TSet<FString> Flags, Cleared, Notes;
    std::vector<Malediction::WorldEnemyMemory> WorldEnemyMemory;
    Malediction::WorldEngagementPlan ActiveWorldEngagement;
    TArray<FDemoButton> Buttons;
    TArray<FDemoCue> Cues;
    std::vector<Malediction::StoryBeat> StoryBeats;
    int StoryChapterId = -1, StoryBeatIndex = -1;
    float StoryBeatTime = 0, StoryBeatDuration = 0;
    int StoryLastPainting = -1;
    bool StoryVoiceStarted = false;
    bool StoryEffectStarted = false;
    UPROPERTY() TObjectPtr<UAudioComponent> StoryEffect;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> StoryEffects;
    FString StoryRenderedTexture;
    int StoryRenderedPanel = -1;
    std::uint64_t ReactionInputToken = 0;
    float ReactionFirstPress = -1;
    Malediction::ConcurrentDodgeTimeline DodgeTimeline;
    const Malediction::AuthoredBank* DodgeBank=nullptr;
    Malediction::DodgeProjectileFlight DodgeFlight;
    float DodgePaintedTop=0,DodgeFarLeft=0;
    FString DodgeUnavailable;
    int DodgeReplaysSkipped=0;
    FString CharacterName = TEXT("The Condemned"), NameBeforeEditing, Toast, Dialogue, Speaker, ActiveEncounter, ActiveTitle, MusicName, CombatDescription, SaveFailureNotice;
    float Time = 0, ScreenTime = 0, ToastTime = 0, DialogueTime = 0, FootstepTime = 0, EncounterCooldown = 0;
    float S = 1, OX = 0, OY = 0, MusicVolume = .70f, SFXVolume = .60f, VoiceVolume = 1.f, Brightness = 1;
    bool ReducedMotion = false, Subtitles = true, Naming = false, HasCharacter = false, Moving = false, Smoke = false, SettingsLoaded = false;
    int AnimationIndex = -1, SmokeStage = -1;
    TSet<int32> AnimationValuesApplied;
    int SmokeAtlasReview = -1;
    int SmokeAppearancePoseReview = -1;
    int SmokeAuthoredBankReview=-1,SmokeAuthoredHeadReview=0;
    bool SmokeAuthoredUntintedReview=false;
    TArray<FCombatRenderWitness> AuthoredPoseDrawWitnesses;
    float AnimationTime = 0, DisplayHP = 78, DisplayResource = 60, SmokeTime = 0;
    float BattleBarkTime = -100;
    int BattleBarkCount = 0;
    TArray<float> EnemyDisplayHP;
    FCombatRenderWitness CombatRenderWitness;
    FCombatForecastRenderWitness CombatForecastDrawWitness;
    FCombatRenderWitness LastAuthoredDrawWitness;
    uint64 LastAuthoredDrawFrame=MAX_uint64;
    int LastAuthoredDrawTriangles=0;
    Malediction::CombatBloodHistory BloodHistory;
    TArray<FActorRenderWitness> ActorRenderWitnesses;
    int UntexturedPrimitiveCount=0,TexturedVisualCount=0,WorldDressingDrawCount=0;
    TMap<FString,FVector4> WorldDressingDrawBounds;
    int LastRigTriangleCount=0,LastRigCell=0;
    int AppearanceHeadDrawCount=0,AppearanceMaterialDrawCount=0,LastAppearanceHeadTriangles=0,LastAppearanceVariant=0,LastAppearanceView=0;
    uint64 LastHUDDrawFrame=MAX_uint64;
    FDelegateHandle SmokeScreenshotProcessedHandle;
    FDelegateHandle SmokeScreenshotPixelsHandle;
    float SmokeCaptureWriteMs=0;
    TSharedPtr<FJsonObject> SmokePendingCapture;
    FString SmokePendingCaptureName;
    int SmokeQueuedCaptures=0,SmokeCapturedDraws=0,SmokeInvalidCaptures=0;
    TArray<FIntPoint> FullscreenModes;
    bool DisplayModesKnown = false;
    TArray<FString> SmokeErrors;
    int SmokeChecks = 0;

    void SetScreen(EDemoScreen Next);
    void Command(const FString& Id);
    void BeginCharacter();
    void StartRiot();
    void AdvanceIntro();
    void StartStoryChapter(int Chapter);
    void NextStoryBeat();
    void PlayStoryEffect(const char* Name,float Gain);
    void StopStoryEffects();
    void MovePlayer(float Delta);
    float WorldSkirmishTime(const Malediction::Person& Person) const;
    Malediction::WorldSkirmishMotion WorldSkirmishState(const Malediction::Room& Room,const Malediction::Person& Person) const;
    Malediction::WorldActorMotion WorldPersonMotion(const Malediction::Room& Room,const Malediction::Person& Person) const;
    bool WorldPersonCanEngage(const Malediction::Room& Room,const Malediction::Person& Person) const;
    void UpdateWorldSkirmishes(float Delta);
    void InterruptWorldSkirmish(const Malediction::Room& Room,const Malediction::Person& Person);
    bool RecordWorldSkirmishBattle();
    std::vector<Malediction::WorldEnemySnapshot> WorldEngagementSnapshots(const Malediction::Room& Room) const;
    void StartWorldEngagement(const Malediction::Encounter& Entry,const Malediction::WorldEngagementPlan& Plan);
    void Interact();
    void FightNearest();
    bool Walkable(float X, float Y) const;
    void EnterArea(int Next);
    FString Objective() const;
    FString DoorReason() const;
    void Encounter(const Malediction::Encounter& Entry);
    void Act(Malediction::ActionId Action,Malediction::AttackIntent Intent=Malediction::AttackIntent::Normal);
    void RecordDodgeInput();
    Malediction::DodgeProjectileFlight IncomingProjectileFlight(const Malediction::AnimationEvent& Event) const;
    void AnimationSound(const Malediction::AnimationEvent& Event);
    void AnimationPhaseSound(const Malediction::AnimationEvent& Event,bool Impact);
    void ApplyAnimationValue(int Index);
    void AddBattleBark(int Actor,bool Hurt=false,bool Opening=false);
    float AnimationDuration(const Malediction::AnimationEvent& Event) const;
    void FinishBattle();
    void RetryBattle();
    void Notify(const FString& Text, float Seconds = 4);
    void Unavailable(const FString& Id);
    void Say(const FString& Who, const FString& Text, float Seconds = 6);
    FString SavePath(const FString& File = TEXT("malediction-save.json")) const;
    bool Save(bool Quiet = false, const FString& File = TEXT("malediction-save.json"));
    bool Load(const FString& File = TEXT("malediction-save.json"));
    void SaveSettings();
    void LoadSettings();
    UAudioComponent* Play(const FString& Name, float Volume = 1, bool IsVoice = false);
    void SetMusic(const FString& Name);
    void UpdateMix();
    bool SupportsFullscreen(int Width,int Height) const;
    void SmokeTick(float Delta);
    void SmokeProximityReviewTick();
    bool SmokeApproachProp(int RoomIndex,const char* Id);
    bool SmokeFurnitureReviewTick(float Delta,TFunctionRef<void(FKey,float)> NativeProcessedAnalog);
    TSharedPtr<FJsonObject> SmokeStationDrawReview(int Station,const FString& Screenshot);
    void SmokeWorldSaveCompatibility(const Malediction::CombatModel& CompletedRoute,
        const TSet<FString>& CompletedFlags,const TSet<FString>& CompletedCleared,
        const TSet<FString>& CompletedNotes,const FVector2D& CompletedPosition,
        TFunctionRef<void(FKey)> NativeKey);
    void SmokeAppearanceTick();
    void SmokeSaveRepairTick();
    void SmokeForecastReviewTick();
    void SmokeVanecliftTick();
    void SmokeRunTick();
    bool SmokeCheckSlamGroundDraw(const FCombatRenderWitness& Draw,
        const Malediction::CombatAnimationContext& Context,bool Reduced,float& MaxGroundError) const;
    TSharedPtr<FJsonObject> SmokeForecastDrawJSON() const;
    TSharedPtr<FJsonObject> SmokeCheckAppearanceDraw(const FString& Group,int Choice);
    TSharedPtr<FJsonObject> SmokeCheckAuthoredDrink(const TArray<TSharedPtr<FJsonValue>>& Frames,
        const FString& Label,const Malediction::CombatAnimationContext& Context,bool Unarmed,bool Reduced,Malediction::ActionId Action,int HeadVariant);
    void SmokeBeginCaptureBinding();
    void SmokeQueueCapture(const FString& Filename,const TSharedPtr<FJsonObject>& Frame);
    void SmokeEndCaptureBinding();
    void PerformanceTick();
    void SmokeCheck(bool Result, const FString& Description);

    void R(float X,float Y,float W,float H,FLinearColor Color);
    void Disc(float X,float Y,float Radius,FLinearColor Color,bool Soft=false);
    void Oval(float X,float Y,float RadiusX,float RadiusY,FLinearColor Color,bool Soft=false);
    void Picture(const FString& Name,float X,float Y,float W,float H,FLinearColor Tint=FLinearColor::White);
    void PictureRegion(const FString& Name,float X,float Y,float W,float H,float U,float V,float UW,float VH,FLinearColor Tint=FLinearColor::White);
    void Art(const FString& Name,int Cell,float X,float Y,float W,float H,FLinearColor Tint=FLinearColor::White,float Rotation=0,bool Fit=false);
    void Nine(const FString& Name,int Cell,float X,float Y,float W,float H,float Border,FLinearColor Tint=FLinearColor::White,bool FrameOnly=false);
    void ActorWitness(const FString& Id,const FString& State,const FString& Sheet,const Malediction::CombatMotion& Motion,const Malediction::CombatAnimationContext& Context,float X,float Y,float Height,float WidthScale=1,bool Flip=false,float WorldX=0,float WorldY=0);
    void L(float X,float Y,float X2,float Y2,FLinearColor Color,float Width=1);
    void T(const FString& Text,float X,float Y,float Size=18,FLinearColor Color=FLinearColor(.84f,.80f,.69f,1));
    UFont* FontFor(float Size) const;
    void Gothic(const FString& Text,float X,float Y,float Size,FLinearColor Color);
    void Center(const FString& Text,float X,float Y,float Size=18,FLinearColor Color=FLinearColor(.84f,.80f,.69f,1));
    void Wrap(const FString& Text,float X,float Y,float Width,float Size=18,FLinearColor Color=FLinearColor(.84f,.80f,.69f,1));
    void Panel(float X,float Y,float W,float H,bool Ornate=false);
    void Sigil(float X,float Y,float Radius,FLinearColor Color);
    void Rule(float X,float Y,float W,FLinearColor Color);
    void Frame(float X,float Y,float W,float H);
    void Button(const FString& Id,const FString& Text,float X,float Y,float W=250,float H=45,bool Enabled=true);
    void Bar(const FString& Label,float Value,float Max,float X,float Y,float Width,FLinearColor Color);
    void Atlas(const FString& Name,int Cell,float X,float Y,float W,float H,FLinearColor Tint=FLinearColor::White,bool Flip=false,float Rotation=0);
    void Sprite(int Class,int Cell,float X,float Y,float Height,FLinearColor Tint=FLinearColor::White,bool Flip=false,float Rotation=0);
    FString PlayerAtlasName(int Class) const;
    void EnemySprite(Malediction::EnemyKind Kind,int Pose,float X,float Y,float Height,FLinearColor Tint=FLinearColor::White,float Rotation=0);
    void RigAtlas(const FString& Name,int Cell,float X,float Y,float Height,float WidthScale,const Malediction::CombatRig& Rig,FLinearColor Tint,bool Flip=false,const Malediction::CombatHeldPose* HeldPose=nullptr,const Malediction::CombatHeldItem* HeldItem=nullptr);
    void DrawCombatHeldItem(const Malediction::CombatHeldItem& HeldItem);
    UMaterialInstanceDynamic* AppearanceMID(const FString& Sheet,int Cell,bool HeadSheet=false,int Variant=0,int View=0,bool Foreground=false);
    UMaterialInstanceDynamic* AuthoredAppearanceMID(const Malediction::AuthoredSelection& Selection,bool Foreground=false);
    bool AppearanceSwatch(int Choice,bool Skin,float X,float Y,float W,float H);
    bool AuthoredSprite(const Malediction::AuthoredSelection& Selection,float X,float Y,float Height,FLinearColor Tint,bool Flip=false);
    void AuthoredActorWitness(const FString& Id,const FString& State,const Malediction::AuthoredSelection& Selection,const Malediction::CombatAnimationContext& Context,float X,float Y,float Height,bool Flip=false,float WorldX=0,float WorldY=0,float Speed=0);
    bool GuardChair(float X,float Y,float Height,FLinearColor Tint,bool Flip=false);
    void RigHead(int Class,int Cell,const FString& BodySheet,float X,float Y,float Height,float WidthScale,const Malediction::CombatRig& Rig,FLinearColor Tint,bool Flip=false);
    void HeadPortrait(int Class,int Variant,float X,float Y,float W,float H,FLinearColor Tint=FLinearColor::White);
    void DrawAppearancePoseReview();
    void DrawAuthoredPoseReview();
    void SmokeAuthoredTick();
    void SmokeLocomotionTick();
    void CombatSprite(int Class,const Malediction::CombatMotion& Motion,float X,float Y,float Height,FLinearColor Tint=FLinearColor::White,const Malediction::CombatHeldPose* HeldPose=nullptr,const Malediction::CombatHeldItem* HeldItem=nullptr);
    void CombatEnemySprite(Malediction::EnemyKind Kind,const Malediction::CombatMotion& Motion,float X,float Y,float Height,FLinearColor Tint=FLinearColor::White);
    FLinearColor ClassColor() const;
    FLinearColor AppearanceColor() const;
    void DrawBackdrop();
    void DrawMain();
    void DrawCreation();
    void DrawIntro();
    void DrawWorld(bool Cinematic=false);
    void DrawCombat();
    void DrawEffects(const Malediction::AnimationEvent& Event,float Progress,FVector2D From,FVector2D To,float AttackScale,float TargetScale,float FloorY);
    void DrawCombatBlood(bool GroundOnly);
    void DrawOverlay();
    void DrawSettings();
    void DrawJournal();
    void DrawInventory();
    void DrawEnding();
};
