#include "MaledictionGame.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "RHIGlobals.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Slate/SceneViewport.h"
#include "Framework/Application/SlateApplication.h"

using namespace Malediction;

void AMaledictionHUD::PerformanceTick()
{
    // Measure real game-frame throughput. No screenshot, audio recording,
    // synchronous render fence or per-frame log is issued inside the sample.
    static const TCHAR* Names[]={TEXT("main-menu"),TEXT("dense-riot-gallery"),TEXT("vampire-combat"),TEXT("werewolf-authored-gallery-brawl"),TEXT("necromancer-boss-combat")};
    static int CaseIndex=-1,Phase=0,WarmFrames=0,InvalidFrames=0,MinTextures=MAX_int32,MaxTextures=0,MaxActors=0,MaxTriangles=0;
    static uint64 PreviousFrame=MAX_uint64,PreviousDrawFrame=0,FirstMeasuredDrawFrame=0;
    static double WarmStarted=0,MeasuredStarted=0,PreviousTick=0,WarmSeconds=5,SampleSeconds=10;
    static double TextureTotal=0,TriangleTotal=0;
    static TArray<double> Intervals;
    static TArray<TSharedPtr<FJsonValue>> Results;
    static TArray<TSharedPtr<FJsonValue>> ResolvedActionIds,ResolvedActionNames;
    static int NextAction=0,ResolvedActions=0,AnimatedFrames=0,AttackFrames=0,BloodFrames=0,AirborneBloodFrames=0,RetainedStainMaximum=0,ActionFailures=0;
    static FString Directory,StartedUtc;
    UGameViewportClient* Client=GetWorld()->GetGameViewport();
    FSceneViewport* Viewport=Client?Client->GetGameViewport():nullptr;
    const double Now=FPlatformTime::Seconds();
    const bool ActiveCombat=FParse::Param(FCommandLine::Get(),TEXT("MaledictionPerfActiveCombat"));
    const bool ActiveCase=ActiveCombat&&CaseIndex>=2;
    auto PlannedAction=[&](int Index) {
        static const ActionId Cycle[3][3]={{ActionId::Attack,ActionId::BloodProjectile,ActionId::Bite},
            {ActionId::Attack,ActionId::Scratch,ActionId::RendingCleave},
            {ActionId::SoulBolt,ActionId::GraveDrain,ActionId::NightsVerdict}};
        return Cycle[FMath::Clamp(CaseIndex-2,0,2)][Index%3];
    };
    auto QueueSettled=[&]() {
        return AnimationIndex<0&&CombatRenderWitness.EventIndex<0&&(Combat.Round==0||BloodHistory.IsArchived(Combat.Round));
    };
    auto DriveCombat=[&](bool Measured) {
        if(!ActiveCase||Screen!=EDemoScreen::Combat||!QueueSettled())return;
        // Synthetic stress fixture: restore only after the complete natural
        // queue and its idle/archive draw. Values are never changed mid-hit.
        Combat.Player.Health=Combat.Player.MaxHealth;Combat.Player.Resource=Combat.Player.MaxResource;
        Combat.HealingDraughts=7;Combat.ResourceTonics=7;
        for(auto& Enemy:Combat.Enemies)Enemy.Health=Enemy.MaxHealth;
        DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);
        EnemyDisplayHP.Empty();for(const auto& Enemy:Combat.Enemies)EnemyDisplayHP.Add(static_cast<float>(Enemy.Health));
        const ActionId Action=PlannedAction(NextAction);const int Before=Combat.Round;
        Act(Action);
        if(Combat.Round==Before+1&&AnimationIndex>=0) {
            ++NextAction;
            if(Measured) {
                ++ResolvedActions;ResolvedActionIds.Add(MakeShared<FJsonValueNumber>(static_cast<int>(Action)));
                ResolvedActionNames.Add(MakeShared<FJsonValueString>(UTF8_TO_TCHAR(ActionName(Action))));
            }
        }else if(Measured)++ActionFailures;
    };
    if(CaseIndex<0) {
        FString Tag;FParse::Value(FCommandLine::Get(),TEXT("MaledictionReviewTag="),Tag);
        if(Tag.IsEmpty())Tag=TEXT("native-performance");
        for(TCHAR C:Tag)if(!FChar::IsAlnum(C)&&C!=TEXT('-')&&C!=TEXT('_')) {Tag=TEXT("native-performance");break;}
        Directory=FPaths::ProjectSavedDir()/TEXT("PerformanceReview")/Tag;IFileManager::Get().MakeDirectory(*Directory,true);
        float Warm=5,Sample=10;FParse::Value(FCommandLine::Get(),TEXT("MaledictionPerfWarmup="),Warm);FParse::Value(FCommandLine::Get(),TEXT("MaledictionPerfSeconds="),Sample);
        WarmSeconds=FMath::Clamp(static_cast<double>(Warm),3.,15.);SampleSeconds=FMath::Clamp(static_cast<double>(Sample),5.,30.);
        StartedUtc=FDateTime::UtcNow().ToIso8601();
        for(const TCHAR* Name:{TEXT("t.MaxFPS"),TEXT("r.VSync"),TEXT("t.IdleWhenNotForeground")})
            if(IConsoleVariable* Variable=IConsoleManager::Get().FindConsoleVariable(Name))Variable->Set(0.f,ECVF_SetByCode);
        FApp::SetUseFixedTimeStep(false);
        if(GEngine) {GEngine->bUseFixedFrameRate=false;GEngine->bSmoothFrameRate=false;GEngine->bForceDisableFrameRateSmoothing=true;}
        CaseIndex=0;Phase=0;
    }
    if(Phase==0) {
        SelectedClass=CaseIndex<2?2:CaseIndex-2;CharacterName=TEXT("Performance review");BeginCharacter();
        Flags.Add(TEXT("riot"));Flags.Add(TEXT("opening_guards_dead"));Flags.Add(TEXT("cell_key"));Flags.Add(TEXT("cell_open"));Flags.Add(TEXT("weapon"));
        DialogueTime=0;ToastTime=0;EncounterCooldown=100000;ReducedMotion=false;Brightness=1;MusicVolume=.70f;SFXVolume=.72f;VoiceVolume=1;
        Combat.Unarmed=false;CombatMenu=0;Target=0;AnimationIndex=-1;AnimationTime=0;
        if(CaseIndex==0)SetScreen(EDemoScreen::Main);
        else if(CaseIndex==1) {Area=4;Position=FVector2D(27,20.5);Camera=Position;SetScreen(EDemoScreen::Explore);}
        else {
            Combat.GrantXP(260);Area=CaseIndex==4?5:CaseIndex==3?4:0;
            BloodHistory.Reset();
            if(CaseIndex==4)Combat.BeginBattle({EnemyKind::Boss},false);
            else if(CaseIndex==3)Combat.BeginBattle({EnemyKind::Guard,EnemyKind::Prisoner},false);
            else Combat.BeginBattle({EnemyKind::Guard},true);
            if(ActiveCombat) {
                Combat.Player.MaxHealth=FMath::Max(1000,Combat.Player.MaxHealth);Combat.Player.Health=Combat.Player.MaxHealth;
                for(auto& Enemy:Combat.Enemies)Enemy.Health=Enemy.MaxHealth=FMath::Max(1000,Enemy.MaxHealth);
            }
            ActiveTitle=Names[CaseIndex];DisplayHP=static_cast<float>(Combat.Player.Health);DisplayResource=static_cast<float>(Combat.Player.Resource);
            EnemyDisplayHP.Empty();for(const auto& E:Combat.Enemies)EnemyDisplayHP.Add(static_cast<float>(E.Health));
            SetScreen(EDemoScreen::Combat);
        }
        Intervals.Empty();WarmFrames=0;InvalidFrames=0;MinTextures=MAX_int32;MaxTextures=0;MaxActors=0;MaxTriangles=0;TextureTotal=0;TriangleTotal=0;
        NextAction=0;ResolvedActions=0;AnimatedFrames=0;AttackFrames=0;BloodFrames=0;AirborneBloodFrames=0;RetainedStainMaximum=0;ActionFailures=0;
        ResolvedActionIds.Empty();ResolvedActionNames.Empty();CombatRenderWitness=FCombatRenderWitness{};
        WarmStarted=Now;PreviousTick=Now;PreviousFrame=GFrameCounter;Phase=1;return;
    }
    if(GFrameCounter==PreviousFrame)return;
    const uint64 FrameAdvance=GFrameCounter-PreviousFrame;
    PreviousFrame=GFrameCounter;
    if(Phase==1) {
        ++WarmFrames;
        if(Now-WarmStarted<WarmSeconds||WarmFrames<30) {DriveCombat(false);return;}
        // Begin the measured action cycle at a real turn boundary, so a long
        // warmup queue cannot consume most of the measured action coverage.
        if(ActiveCase&&!QueueSettled())return;
        // Finish queued first-use rendering before starting the timed sample.
        FlushRenderingCommands();
        MeasuredStarted=FPlatformTime::Seconds();PreviousTick=MeasuredStarted;PreviousDrawFrame=LastHUDDrawFrame;FirstMeasuredDrawFrame=0;NextAction=0;Phase=2;return;
    }
    const double Interval=(Now-PreviousTick)*1000.;PreviousTick=Now;
    if(Interval>0&&FMath::IsFinite(Interval))Intervals.Add(Interval);else ++InvalidFrames;
    const EDemoScreen Expected=CaseIndex==0?EDemoScreen::Main:CaseIndex==1?EDemoScreen::Explore:EDemoScreen::Combat;
    const bool FreshDraw=FrameAdvance==1&&LastHUDDrawFrame>PreviousDrawFrame&&LastHUDDrawFrame<=GFrameCounter&&GFrameCounter-LastHUDDrawFrame<=1;
    if(Screen!=Expected||TexturedVisualCount<=0||UntexturedPrimitiveCount!=0||!Viewport||!FreshDraw)++InvalidFrames;
    PreviousDrawFrame=LastHUDDrawFrame;if(FirstMeasuredDrawFrame==0)FirstMeasuredDrawFrame=LastHUDDrawFrame;
    MinTextures=FMath::Min(MinTextures,TexturedVisualCount);MaxTextures=FMath::Max(MaxTextures,TexturedVisualCount);
    MaxActors=FMath::Max(MaxActors,ActorRenderWitnesses.Num());MaxTriangles=FMath::Max(MaxTriangles,CombatRenderWitness.TriangleCount);
    TextureTotal+=TexturedVisualCount;TriangleTotal+=CombatRenderWitness.TriangleCount;
    if(ActiveCase) {
        AnimatedFrames+=CombatRenderWitness.EventIndex>=0;
        AttackFrames+=CombatRenderWitness.EventIndex>=0&&IsAttackAnimation(CombatRenderWitness.Type);
        BloodFrames+=CombatRenderWitness.BloodParticleCount>0||CombatRenderWitness.BloodStainCount>0;
        AirborneBloodFrames+=CombatRenderWitness.BloodParticleCount>0;
        RetainedStainMaximum=FMath::Max(RetainedStainMaximum,CombatRenderWitness.HistoricalBloodStains);
    }
    if(Now-MeasuredStarted<SampleSeconds) {DriveCombat(true);return;}
    SmokeCheck(Intervals.Num()>=30&&InvalidFrames==0,FString(Names[CaseIndex])+TEXT(": measured actual textured stable game frames without capture IO"));
    if(ActiveCase)SmokeCheck(ResolvedActions>=2&&ActionFailures==0&&AnimatedFrames>0&&AttackFrames>0&&BloodFrames>0&&AirborneBloodFrames>0,
        FString(Names[CaseIndex])+TEXT(": sustained natural combat queues resolve at least two legal actions and render attack plus airborne/ground blood frames"));
    double Sum=0;int Over60=0,Over30=0;TArray<TSharedPtr<FJsonValue>> Raw;
    for(double Value:Intervals) {Sum+=Value;Over60+=Value>1000./60;Over30+=Value>1000./30;Raw.Add(MakeShared<FJsonValueNumber>(Value));}
    Intervals.Sort();
    auto Percentile=[&](double P) {return Intervals.IsEmpty()?0.:Intervals[FMath::Clamp(FMath::CeilToInt((Intervals.Num()-1)*P),0,Intervals.Num()-1)];};
    const double Count=FMath::Max(1,Intervals.Num()),P95=Percentile(.95);
    auto Result=MakeShared<FJsonObject>();Result->SetStringField(TEXT("id"),Names[CaseIndex]);Result->SetNumberField(TEXT("frames"),Intervals.Num());
    Result->SetNumberField(TEXT("warmupSeconds"),MeasuredStarted-WarmStarted);Result->SetNumberField(TEXT("warmupFrames"),WarmFrames);
    Result->SetNumberField(TEXT("measuredSeconds"),Sum/1000.);Result->SetNumberField(TEXT("meanFPS"),Sum>0?Intervals.Num()*1000./Sum:0);
    Result->SetNumberField(TEXT("meanFrameMs"),Sum/Count);Result->SetNumberField(TEXT("p50FrameMs"),Percentile(.5));Result->SetNumberField(TEXT("p95FrameMs"),P95);
    Result->SetNumberField(TEXT("p99FrameMs"),Percentile(.99));Result->SetNumberField(TEXT("worstFrameMs"),Intervals.IsEmpty()?0.:Intervals.Last());
    Result->SetNumberField(TEXT("framesOver16_67msPercent"),Over60*100./Count);Result->SetNumberField(TEXT("framesOver33_33msPercent"),Over30*100./Count);
    Result->SetBoolField(TEXT("p95Within60FPSBudget"),P95<=1000./60);Result->SetBoolField(TEXT("p95Within30FPSBudget"),P95<=1000./30);
    Result->SetNumberField(TEXT("invalidFrames"),InvalidFrames);Result->SetNumberField(TEXT("minimumTextureDraws"),MinTextures);
    Result->SetNumberField(TEXT("firstActualHUDDrawFrame"),static_cast<double>(FirstMeasuredDrawFrame));Result->SetNumberField(TEXT("lastActualHUDDrawFrame"),static_cast<double>(LastHUDDrawFrame));
    Result->SetBoolField(TEXT("everySampleHasFreshHUDDraw"),InvalidFrames==0);
    Result->SetNumberField(TEXT("meanTextureDraws"),TextureTotal/Count);Result->SetNumberField(TEXT("maximumTextureDraws"),MaxTextures);
    Result->SetNumberField(TEXT("maximumActorWitnesses"),MaxActors);Result->SetNumberField(TEXT("meanCombatTriangles"),TriangleTotal/Count);Result->SetNumberField(TEXT("maximumCombatTriangles"),MaxTriangles);
    Result->SetBoolField(TEXT("activeCombatVariant"),ActiveCase);Result->SetBoolField(TEXT("syntheticSustainedActionFixture"),ActiveCase);
    Result->SetNumberField(TEXT("resolvedActionCount"),ResolvedActions);Result->SetNumberField(TEXT("failedActionCount"),ActionFailures);
    Result->SetNumberField(TEXT("animatedFrameCount"),AnimatedFrames);Result->SetNumberField(TEXT("attackFrameCount"),AttackFrames);
    Result->SetNumberField(TEXT("bloodFrameCount"),BloodFrames);Result->SetNumberField(TEXT("airborneBloodFrameCount"),AirborneBloodFrames);
    Result->SetNumberField(TEXT("retainedStainMaximum"),RetainedStainMaximum);
    Result->SetArrayField(TEXT("resolvedActionIds"),ResolvedActionIds);Result->SetArrayField(TEXT("resolvedActionNames"),ResolvedActionNames);
    TArray<TSharedPtr<FJsonValue>> Planned; if(ActiveCase)for(int I=0;I<3;++I)Planned.Add(MakeShared<FJsonValueNumber>(static_cast<int>(PlannedAction(I))));
    Result->SetArrayField(TEXT("plannedActionIds"),Planned);
    Result->SetNumberField(TEXT("syntheticPlayerMaxHealth"),ActiveCase?Combat.Player.MaxHealth:0);
    Result->SetStringField(TEXT("fixtureRestorationPolicy"),ActiveCase?TEXT("Health/resource/supplies restored between completed natural turn queues and their idle ground-history draw only."):TEXT("No sustained-action fixture."));
    Result->SetArrayField(TEXT("frameIntervalsMs"),Raw);Results.Add(MakeShared<FJsonValueObject>(Result));
    ++CaseIndex;Phase=0;
    if(CaseIndex<5)return;
    const float EngineTickLimit=GEngine?GEngine->GetMaxTickRate(1.f/60,false):-1.f;
    SmokeCheck(GEngine&&!GEngine->bUseFixedFrameRate&&!GEngine->bSmoothFrameRate&&EngineTickLimit==0,
        TEXT("Performance sample used an uncapped engine without fixed-rate or smoothed tick limits"));
    auto Root=MakeShared<FJsonObject>();Root->SetBoolField(TEXT("passed"),SmokeErrors.IsEmpty());Root->SetNumberField(TEXT("checks"),SmokeChecks);
    Root->SetStringField(TEXT("reviewType"),TEXT("performance"));Root->SetStringField(TEXT("directory"),Directory);Root->SetStringField(TEXT("startedUtc"),StartedUtc);
    Root->SetStringField(TEXT("finishedUtc"),FDateTime::UtcNow().ToIso8601());Root->SetStringField(TEXT("engine"),FEngineVersion::Current().ToString());
    Root->SetStringField(TEXT("cpu"),FPlatformMisc::GetCPUBrand());Root->SetStringField(TEXT("gpu"),GRHIAdapterName);
    Root->SetStringField(TEXT("gpuDriver"),GRHIAdapterUserDriverVersion);Root->SetNumberField(TEXT("gpuVendorId"),GRHIVendorId);Root->SetNumberField(TEXT("gpuDeviceId"),GRHIDeviceId);
    Root->SetNumberField(TEXT("physicalCores"),FPlatformMisc::NumberOfCores());Root->SetNumberField(TEXT("logicalCores"),FPlatformMisc::NumberOfCoresIncludingHyperthreads());
    Root->SetNumberField(TEXT("renderWidth"),Viewport?Viewport->GetSizeXY().X:0);Root->SetNumberField(TEXT("renderHeight"),Viewport?Viewport->GetSizeXY().Y:0);
    Root->SetBoolField(TEXT("offscreen"),FSlateApplication::Get().IsRenderingOffScreen());Root->SetBoolField(TEXT("screenshotsDuringSampling"),false);
    Root->SetBoolField(TEXT("activeCombatVariant"),ActiveCombat);Root->SetBoolField(TEXT("syntheticSustainedActionFixture"),ActiveCombat);
    Root->SetBoolField(TEXT("audioRecordingDuringSampling"),false);Root->SetBoolField(TEXT("movieRecordingDuringSampling"),false);
    Root->SetBoolField(TEXT("fixedTimeStep"),FApp::UseFixedTimeStep());
    Root->SetBoolField(TEXT("engineFixedFrameRate"),GEngine&&GEngine->bUseFixedFrameRate);Root->SetBoolField(TEXT("engineSmoothFrameRate"),GEngine&&GEngine->bSmoothFrameRate);
    Root->SetNumberField(TEXT("engineTickRateLimit"),EngineTickLimit);Root->SetBoolField(TEXT("runningOnBattery"),FPlatformMisc::IsRunningOnBattery());
    for(const TCHAR* Name:{TEXT("t.MaxFPS"),TEXT("r.VSync"),TEXT("t.IdleWhenNotForeground")})
        if(const IConsoleVariable* Variable=IConsoleManager::Get().FindConsoleVariable(Name))Root->SetNumberField(Name,Variable->GetFloat());
    Root->SetArrayField(TEXT("cases"),Results);
    Root->SetStringField(TEXT("scope"),ActiveCombat
        ?TEXT("Uncapped monotonic game-frame intervals with no screenshot/movie/audio recording or per-frame log in timed windows. Main menu, dense world patrols and three synthetic sustained-combat fixtures using legal Act calls and complete natural queues. At least1000 maximum health prevents fixture deaths; health/resources/supplies restore only between queues. Actual draw witnesses count animation/attack/airborne and ground blood frames. This is FX throughput, not difficulty, human input, isolated GPU timing or guaranteed performance on other hardware. Budget flags remain descriptive.")
        :TEXT("Uncapped monotonic intervals between actual game-frame HUD ticks after per-state warmup and one pre-sample render fence. No screenshot/movie/audio recording or per-frame log in timed windows. Main menu, dense world patrols, three class combat idle/breathing scenes with normal visual effects. Throughput/percentiles include CPU/GPU/presentation waits; this is not separate GPU kernel timing or a worst-case attack benchmark. Budget flags are descriptive; passed means a valid measurement, not a guaranteed performance rating on other hardware."));
    TArray<TSharedPtr<FJsonValue>> Errors;for(const FString& Error:SmokeErrors)Errors.Add(MakeShared<FJsonValueString>(Error));Root->SetArrayField(TEXT("errors"),Errors);
    FString Json;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));FFileHelper::SaveStringToFile(Json,*(Directory/TEXT("Performance-review.json")));
    Smoke=false;FPlatformMisc::RequestExit(false);
}
