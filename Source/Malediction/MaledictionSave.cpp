#include "MaledictionGame.h"
#include "AppearanceModel.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Components/AudioComponent.h"
#include <cmath>
#include <utility>
#include <cstdio>
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace MaledictionSavePrivate
{
constexpr int32 Version = 1;
constexpr int64 MaxSaveBytes = 64 * 1024;

bool Number(const FJsonObject& Object, const TCHAR* Key, double& Out)
{
    const TSharedPtr<FJsonValue> Value = Object.TryGetField(Key);
    return Value.IsValid() && Value->Type == EJson::Number
        && Value->TryGetNumber(Out) && std::isfinite(Out);
}

bool Integer(const FJsonObject& Object, const TCHAR* Key, int32 Min, int32 Max, int32& Out)
{
    double Value = 0;
    if (!Number(Object, Key, Value) || Value < Min || Value > Max || std::floor(Value) != Value)
        return false;
    Out = static_cast<int32>(Value);
    return true;
}

bool Boolean(const FJsonObject& Object, const TCHAR* Key, bool& Out)
{
    const TSharedPtr<FJsonValue> Value = Object.TryGetField(Key);
    return Value.IsValid() && Value->Type == EJson::Boolean && Value->TryGetBool(Out);
}

bool Text(const FJsonObject& Object, const TCHAR* Key, FString& Out, int32 MaxLength = 128)
{
    const TSharedPtr<FJsonValue> Value = Object.TryGetField(Key);
    if (!Value.IsValid() || Value->Type != EJson::String || !Value->TryGetString(Out)
        || Out.Len() > MaxLength)
        return false;
    for (TCHAR Character : Out)
        if (Character < TEXT(' ') || Character == 127)
            return false;
    return true;
}

TArray<TSharedPtr<FJsonValue>> WriteSet(const TSet<FString>& Set)
{
    TArray<FString> Values = Set.Array();
    Values.Sort();
    TArray<TSharedPtr<FJsonValue>> Result;
    for (const FString& Value : Values)
        Result.Add(MakeShared<FJsonValueString>(Value));
    return Result;
}

bool ReadSet(const FJsonObject& Object, const TCHAR* Key, TSet<FString>& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
    const TSharedPtr<FJsonValue> Field = Object.TryGetField(Key);
    if (!Field.IsValid() || Field->Type != EJson::Array
        || !Object.TryGetArrayField(Key, Array) || !Array || Array->Num() > 256)
        return false;
    for (const TSharedPtr<FJsonValue>& Value : *Array)
    {
        FString Item;
        if (!Value.IsValid() || Value->Type != EJson::String || !Value->TryGetString(Item)
            || Item.IsEmpty() || Item.Len() > 128)
            return false;
        for (TCHAR Character : Item)
            if (Character < TEXT(' ') || Character == 127)
                return false;
        Out.Add(Item);
    }
    return true;
}

TArray<TSharedPtr<FJsonValue>> WriteWorldEnemyMemory(const std::vector<Malediction::WorldEnemyMemory>& Memory)
{
    TArray<TSharedPtr<FJsonValue>> Result;
    for(const auto& Entry:Memory) {
        auto Object=MakeShared<FJsonObject>();Object->SetStringField(TEXT("id"),UTF8_TO_TCHAR(Entry.Id.c_str()));
        Object->SetNumberField(TEXT("x"),Entry.X);Object->SetNumberField(TEXT("y"),Entry.Y);
        Object->SetNumberField(TEXT("health"),Entry.Health);Object->SetNumberField(TEXT("max_health"),Entry.MaxHealth);
        Result.Add(MakeShared<FJsonValueObject>(Object));
    }
    return Result;
}
bool ReadWorldEnemyMemory(const FJsonObject& Object,std::vector<Malediction::WorldEnemyMemory>& Out)
{
    if(!Object.HasField(TEXT("world_enemy_memory"))&&!Object.HasField(TEXT("worldEnemyMemoryVersion")))return true;
    int32 VersionNumber=0;
    const TArray<TSharedPtr<FJsonValue>>* Array=nullptr;
    if(!Integer(Object,TEXT("worldEnemyMemoryVersion"),1,1,VersionNumber)
        ||!Object.TryGetArrayField(TEXT("world_enemy_memory"),Array)||!Array||Array->Num()>256)return false;
    for(const auto& Value:*Array) {
        if(!Value.IsValid()||Value->Type!=EJson::Object)return false;
        const auto Entry=Value->AsObject();FString Id;double X=0,Y=0;int32 Health=0,Maximum=0;
        if(!Entry.IsValid()||!Text(*Entry,TEXT("id"),Id,128)||Id.IsEmpty()
            ||!Number(*Entry,TEXT("x"),X)||!Number(*Entry,TEXT("y"),Y)
            ||!Integer(*Entry,TEXT("health"),1,MAX_int32,Health)||!Integer(*Entry,TEXT("max_health"),1,MAX_int32,Maximum))return false;
        Out.push_back({TCHAR_TO_UTF8(*Id),static_cast<float>(X),static_cast<float>(Y),Health,Maximum});
    }
    return true;
}

bool ReadDocument(const FString& Path, TSharedPtr<FJsonObject>& Out)
{
    if (Path.IsEmpty()) return false;
    const int64 Bytes = IFileManager::Get().FileSize(*Path);
    if (Bytes <= 0 || Bytes > MaxSaveBytes) return false;
    FString Data;
    if (!FFileHelper::LoadFileToString(Data, *Path) || Data.Len() > MaxSaveBytes)
        return false;
    return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data), Out) && Out.IsValid();
}

bool WriteAtomic(const FString& Path, const TSharedRef<FJsonObject>& Object)
{
    if (Path.IsEmpty()) return false;
    FString Data;
    if (!FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Data))
        || Data.Len() > MaxSaveBytes)
        return false;
    IFileManager& Files = IFileManager::Get();
    if (!Files.MakeDirectory(*FPaths::GetPath(Path), true)) return false;
    // A unique sibling keeps the replacement on the same volume and does not
    // erase the last valid save if writing or replacing fails.
    const FString Temporary = Path + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
    if (!FFileHelper::SaveStringToFile(Data, *Temporary,
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        Files.Delete(*Temporary, false, false, true);
        return false;
    }
#if PLATFORM_WINDOWS
    // IFileManager::Move deletes the destination before moving. MoveFileExW
    // instead performs a same-volume replacement while retaining the old save
    // if the replacement cannot be completed.
    const bool Result = ::MoveFileExW(*Temporary, *Path,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    const bool Result = std::rename(TCHAR_TO_UTF8(*Temporary), TCHAR_TO_UTF8(*Path)) == 0;
#endif
    if (!Result) Files.Delete(*Temporary, false, false, true);
    return Result;
}

bool ValidPosition(const Malediction::Room& Room, double X, double Y, const TSet<FString>& Flags)
{
    if (!std::isfinite(X) || !std::isfinite(Y) || X <= .4 || Y <= .4
        || X >= Room.Width - .4 || Y >= Room.Height - .4)
        return false;
    for (double DX : {-.19, .19})
        for (double DY : {-.12, .12})
        {
            const Malediction::Tile Tile = Malediction::TileAt(Room,
                static_cast<int>(std::floor(X + DX)), static_cast<int>(std::floor(Y + DY)));
            if (!Malediction::TileSupportsWalking(Tile))
                return false;
        }
    for (const Malediction::Prop& Prop : Room.Props)
    {
        if (!Prop.Blocking || (Prop.Id == "riot_gate" && Flags.Contains(TEXT("cell_open"))))
            continue;
        if (Malediction::PropBlocksPosition(Prop,X,Y,.19,.12)) return false;
    }
    return true;
}
}

FString AMaledictionHUD::SavePath(const FString& File) const
{
    FString Name = File;
    // Exploration autosaves are also used by the packaged smoke test. They must
    // never replace a person's normal character or settings file.
    if (Smoke && Name == TEXT("malediction-save.json")) Name = TEXT("malediction-smoke-save.json");
    if (Smoke && Name == TEXT("malediction-settings.json")) Name = TEXT("malediction-smoke-settings.json");
    if (Name.IsEmpty() || Name.Len() > 96 || Name != FPaths::GetCleanFilename(Name)
        || Name.Contains(TEXT("..")) || !Name.EndsWith(TEXT(".json"), ESearchCase::IgnoreCase))
        return FString();
    for (TCHAR Character : Name)
        if (!FChar::IsAlnum(Character) && Character != TEXT('_')
            && Character != TEXT('-') && Character != TEXT('.'))
            return FString();
    FString Directory = FPlatformMisc::GetEnvironmentVariable(TEXT("MALEDICTION_DATA_DIR"));
    if (Directory.IsEmpty())
    {
#if WITH_EDITOR
        Directory = FPaths::ProjectSavedDir();
#else
        Directory = FPaths::Combine(FPlatformProcess::BaseDir(), TEXT("../../../Saved"));
#endif
    }
    Directory = FPaths::ConvertRelativePathToFull(Directory);
    FPaths::NormalizeDirectoryName(Directory);
    if (!FPaths::CollapseRelativeDirectories(Directory)
        || !Directory.StartsWith(TEXT("K:/"), ESearchCase::IgnoreCase) || Directory.Len() <= 3)
    {
        UE_LOG(LogTemp, Warning, TEXT("Malediction save path must be a directory on K:. Rejected: %s"), *Directory);
        return FString();
    }
    return FPaths::Combine(Directory, Name);
}

bool AMaledictionHUD::Save(bool Quiet, const FString& File)
{
    using namespace MaledictionSavePrivate;
    if (!HasCharacter || Combat.Player.Health <= 0
        || (Screen == EDemoScreen::Combat && !Combat.BattleOver()))
    {
        if (!Quiet) Notify(TEXT("Save after the battle, while your character is alive."));
        return false;
    }
    if(!Malediction::ValidateWorldEnemyMemory(WorldEnemyMemory,Malediction::WorldRooms(),Flags.Contains(TEXT("riot")),Flags.Contains(TEXT("cell_open")))) {Notify(TEXT("Enemy state could not be saved. Previous save kept."),8);return false;}
    const TSharedRef<FJsonObject> Document = MakeShared<FJsonObject>();
    Document->SetNumberField(TEXT("version"), Version);
    Document->SetStringField(TEXT("game"), TEXT("Malediction"));
    Document->SetStringField(TEXT("saved_utc"), FDateTime::UtcNow().ToIso8601());
    Document->SetStringField(TEXT("name"), CharacterName);
    Document->SetNumberField(TEXT("class"), static_cast<int32>(Combat.Class));
    Document->SetNumberField(TEXT("appearanceVersion"), 2);
    Document->SetNumberField(TEXT("cellLayoutVersion"), 2);
    Document->SetNumberField(TEXT("stationLayoutVersion"), 2);
    Document->SetNumberField(TEXT("worldLayoutVersion"), Malediction::WorldLayoutVersion);
    Document->SetNumberField(TEXT("accent"), FMath::Clamp(Accent,0,Malediction::AppearanceClothCount-1));
    Document->SetNumberField(TEXT("build"), 1);
    Document->SetNumberField(TEXT("complexion"), FMath::Clamp(Complexion,0,Malediction::AppearanceToneCount-1));
    Document->SetNumberField(TEXT("eye"), Combat.Class==Malediction::ClassId::Vampire?0:Combat.Class==Malediction::ClassId::Werewolf?2:3);
    Document->SetNumberField(TEXT("head"), FMath::Clamp(Head,0,Malediction::AppearanceHeadCount-1));
    Document->SetNumberField(TEXT("area"), Area);
    Document->SetNumberField(TEXT("x"), Position.X);
    Document->SetNumberField(TEXT("y"), Position.Y);
    Document->SetNumberField(TEXT("facing"), Facing);
    Document->SetNumberField(TEXT("level"), Combat.Player.Level);
    Document->SetNumberField(TEXT("xp"), Combat.Player.XP);
    Document->SetNumberField(TEXT("health"), Combat.Player.Health);
    Document->SetNumberField(TEXT("max_health"), Combat.Player.MaxHealth);
    Document->SetNumberField(TEXT("resource"), Combat.Player.Resource);
    Document->SetNumberField(TEXT("max_resource"), Combat.Player.MaxResource);
    Document->SetNumberField(TEXT("healing_draughts"), Combat.HealingDraughts);
    Document->SetNumberField(TEXT("resource_tonics"), Combat.ResourceTonics);
    Document->SetArrayField(TEXT("flags"), WriteSet(Flags));
    Document->SetArrayField(TEXT("cleared"), WriteSet(Cleared));
    Document->SetArrayField(TEXT("notes"), WriteSet(Notes));
    Document->SetNumberField(TEXT("worldEnemyMemoryVersion"),1);
    Document->SetArrayField(TEXT("world_enemy_memory"),WriteWorldEnemyMemory(WorldEnemyMemory));
    const bool Saved = WriteAtomic(SavePath(File), Document);
    if (Saved)
    {
        SaveFailureNotice.Empty();
        if (!Quiet) Notify(TEXT("Journey saved on K:."));
    }
    else
    {
        // Quiet suppresses routine success messages, never loss of progress.
        // The shared UI retains this notice across screen changes and other
        // reward toasts until a successful retry clears it.
        SaveFailureNotice = TEXT("Save failed. Previous save kept. Check space and access on K:; retry with F5 or Pause > Save.");
        Notify(SaveFailureNotice, 12);
        UE_LOG(LogTemp, Warning, TEXT("Malediction journey save failed: %s"), *SavePath(File));
    }
    return Saved;
}

bool AMaledictionHUD::Load(const FString& File)
{
    using namespace MaledictionSavePrivate;
    auto Invalid = [this]() { Notify(TEXT("This save could not be loaded. Your current journey is unchanged."), 6); return false; };
    TSharedPtr<FJsonObject> Document;
    if (!ReadDocument(SavePath(File), Document)) return Invalid();
    int32 SavedVersion=0, SavedClass=0, SavedArea=0, SavedLevel=0, SavedXP=0;
    int32 SavedHealth=0, SavedResource=0, SavedMaxHealth=0, SavedMaxResource=0;
    int32 SavedAccent=0, SavedBuild=0, SavedComplexion=0, SavedEye=0, SavedHead=0, SavedFacing=0, Draughts=0, Tonics=0;
    FString SavedName, SavedGame;
    double X=0, Y=0;
    TSet<FString> SavedFlags, SavedCleared, SavedNotes;
    std::vector<Malediction::WorldEnemyMemory> SavedEnemyMemory;
    const std::vector<Malediction::Room>& Rooms = Malediction::WorldRooms();
    if (Rooms.empty() || !Integer(*Document,TEXT("version"),Version,Version,SavedVersion)
        || !Text(*Document,TEXT("game"),SavedGame,32) || SavedGame != TEXT("Malediction")
        || !Text(*Document,TEXT("name"),SavedName,64) || SavedName.TrimStartAndEnd().IsEmpty()
        || !Integer(*Document,TEXT("class"),0,2,SavedClass)
        || !Integer(*Document,TEXT("area"),0,static_cast<int32>(Rooms.size())-1,SavedArea)
        || !Integer(*Document,TEXT("facing"),0,3,SavedFacing)
        || !Integer(*Document,TEXT("level"),1,MAX_int32,SavedLevel)
        || !Integer(*Document,TEXT("xp"),0,MAX_int32,SavedXP)
        || !Integer(*Document,TEXT("health"),1,MAX_int32,SavedHealth)
        || !Integer(*Document,TEXT("resource"),0,100,SavedResource)
        || !Integer(*Document,TEXT("max_health"),1,MAX_int32,SavedMaxHealth)
        || !Integer(*Document,TEXT("max_resource"),100,100,SavedMaxResource)
        || !Integer(*Document,TEXT("healing_draughts"),0,Malediction::MaxSupplyCount,Draughts)
        || !Integer(*Document,TEXT("resource_tonics"),0,Malediction::MaxSupplyCount,Tonics)
        || !Number(*Document,TEXT("x"),X) || !Number(*Document,TEXT("y"),Y)
        || !ReadSet(*Document,TEXT("flags"),SavedFlags)
        || !ReadSet(*Document,TEXT("cleared"),SavedCleared)
        || !ReadSet(*Document,TEXT("notes"),SavedNotes))
        return Invalid();
    // Appearance has its own schema: gameplay version-one saves remain valid.
    // Read old choices without committing or rewriting the original document.
    int32 AppearanceVersion=0,CellLayoutVersion=1,StationLayoutVersion=1,SavedWorldLayoutVersion=1;
    if(Document->HasField(TEXT("cellLayoutVersion"))
        &&!Integer(*Document,TEXT("cellLayoutVersion"),1,2,CellLayoutVersion))return Invalid();
    if(Document->HasField(TEXT("stationLayoutVersion"))
        &&!Integer(*Document,TEXT("stationLayoutVersion"),1,2,StationLayoutVersion))return Invalid();
    if(Document->HasField(TEXT("worldLayoutVersion"))
        &&!Integer(*Document,TEXT("worldLayoutVersion"),1,Malediction::WorldLayoutVersion,SavedWorldLayoutVersion))return Invalid();
    const std::vector<Malediction::Room>& SavedLayout = Malediction::WorldRoomsAtVersion(SavedWorldLayoutVersion);
    if(Document->HasField(TEXT("appearanceVersion"))) {
        if(!Integer(*Document,TEXT("appearanceVersion"),2,2,AppearanceVersion)
            ||!Integer(*Document,TEXT("accent"),0,Malediction::AppearanceClothCount-1,SavedAccent)
            ||!Integer(*Document,TEXT("build"),1,1,SavedBuild)
            ||!Integer(*Document,TEXT("complexion"),0,Malediction::AppearanceToneCount-1,SavedComplexion)
            ||!Integer(*Document,TEXT("eye"),0,3,SavedEye)
            ||!Integer(*Document,TEXT("head"),0,Malediction::AppearanceHeadCount-1,SavedHead))return Invalid();
    }else {
        if(!Integer(*Document,TEXT("accent"),0,3,SavedAccent)
            ||!Integer(*Document,TEXT("build"),0,2,SavedBuild)
            ||!Integer(*Document,TEXT("complexion"),0,3,SavedComplexion)
            ||!Integer(*Document,TEXT("eye"),0,2,SavedEye)
            ||!Integer(*Document,TEXT("head"),0,2,SavedHead))return Invalid();
        SavedHead=0;SavedComplexion=FMath::Min(SavedComplexion,Malediction::AppearanceToneCount-1);
        if(SavedAccent==3)SavedAccent=4;
    }
    SavedBuild=1;SavedEye=SavedClass==0?0:SavedClass==1?2:3;
    // Earlier version-one saves opened the cell when the riot began. The
    // dedicated scene now records its own completion before key pickup, so
    // only saves lacking that marker need the legacy open-cell migration.
    if(SavedFlags.Contains(TEXT("riot"))&&!SavedFlags.Contains(TEXT("opening_guards_dead")))
    {
        SavedFlags.Add(TEXT("opening_guards_dead"));
        SavedFlags.Add(TEXT("cell_key"));
        SavedFlags.Add(TEXT("cell_open"));
        for(const auto& Person:Rooms[0].People)
            if(Person.Name=="Gaoler Brack"||Person.Name=="Gaoler Hobb"||Person.Name=="Gaoler Rusk")
                SavedCleared.Add(UTF8_TO_TCHAR(Person.Id.c_str()));
    }
    if(CellLayoutVersion<2&&SavedArea==0&&!ValidPosition(SavedLayout[0],X,Y,SavedFlags))
    {
        // Older four-by-four cell saves may now lie inside the compact cell's
        // side wall or back-wall cot. Only positions that were valid in that
        // original interior are relocated; malformed/outside saves still fail.
        const double OldCotDX=X-10.5,OldCotDY=Y-9.5;
        const bool WasOldCellFloor=std::isfinite(X)&&std::isfinite(Y)
            &&X-.19>=8&&X+.19<12&&Y-.12>=7&&Y+.12<11
            &&OldCotDX*OldCotDX+OldCotDY*OldCotDY>=.55*.55;
        if(WasOldCellFloor) {X=9.5;Y=9.5;}
    }
    if(StationLayoutVersion<2&&!ValidPosition(SavedLayout[static_cast<size_t>(SavedArea)],X,Y,SavedFlags))
    {
        // Only a formerly valid floor point covered by one of the deliberately
        // moved stations can relocate. The document and every other field are
        // unchanged; malformed wall/outside positions are still rejected.
        double MigratedX=X,MigratedY=Y;
        if(Malediction::MigrateLegacyStationPosition(SavedLayout[static_cast<size_t>(SavedArea)],X,Y,
            SavedFlags.Contains(TEXT("cell_open")),MigratedX,MigratedY)) {X=MigratedX;Y=MigratedY;}
    }
    if(SavedWorldLayoutVersion<Malediction::WorldLayoutVersion)
    {
        // A layout migration is only for previously legal positions. Validate
        // the exact historical collision map before looking for current floor;
        // malformed saves must not become a shortcut through locked masonry.
        if(!ValidPosition(SavedLayout[static_cast<size_t>(SavedArea)],X,Y,SavedFlags))return Invalid();
        if(SavedArea==0&&!SavedFlags.Contains(TEXT("cell_open"))
            &&!(X-.19>=9&&X+.19<11&&Y-.12>=8&&Y+.12<11))return Invalid();
        if(!ValidPosition(Rooms[static_cast<size_t>(SavedArea)],X,Y,SavedFlags)
            ||(SavedArea==0&&SavedFlags.Contains(TEXT("cell_open"))&&Malediction::IsOccupiedCellInterior(static_cast<int>(std::floor(X)),static_cast<int>(std::floor(Y)))))
        {
            double MigratedX=X,MigratedY=Y;
            if(!Malediction::MigratePreviousWorldPosition(Rooms[static_cast<size_t>(SavedArea)],X,Y,
                SavedFlags.Contains(TEXT("cell_open")),MigratedX,MigratedY,SavedWorldLayoutVersion))return Invalid();
            X=MigratedX;Y=MigratedY;
        }
    }
    if(!ValidPosition(Rooms[static_cast<size_t>(SavedArea)],X,Y,SavedFlags))return Invalid();
    if(!ReadWorldEnemyMemory(*Document,SavedEnemyMemory)
        ||!Malediction::ValidateWorldEnemyMemory(SavedEnemyMemory,Rooms,SavedFlags.Contains(TEXT("riot")),SavedFlags.Contains(TEXT("cell_open"))))return Invalid();
    for(const auto& Enemy:SavedEnemyMemory)if(SavedCleared.Contains(UTF8_TO_TCHAR(Enemy.Id.c_str())))return Invalid();
    // Rebuild class/level-derived statistics through the model's public API.
    // Saved maxima must match the earned class/level statistics. Progression
    // has no area cap, so legitimate higher levels remain loadable.
    Malediction::CombatModel Restored(1337);
    Restored.SetClass(static_cast<Malediction::ClassId>(SavedClass), TCHAR_TO_UTF8(*SavedName));
    Restored.GrantXP(SavedXP);
    if (Restored.Player.Level != SavedLevel || Restored.Player.MaxHealth != SavedMaxHealth
        || Restored.Player.MaxResource != SavedMaxResource || SavedHealth > Restored.Player.MaxHealth)
        return Invalid();
    Restored.Player.Health = SavedHealth;
    Restored.Player.Resource = SavedResource;
    Restored.HealingDraughts = Draughts;
    Restored.ResourceTonics = Tonics;
    Restored.Log.clear();
    Restored.LastAnimations.clear();
    // Commit only after every field and the position have passed validation.
    Combat = Restored;
    Combat.SetDiceChecks(true);Combat.SetInteractiveReactions(true);
    Checkpoint = Restored;
    SelectedClass = SavedClass;
    CharacterName = SavedName;
    Accent = SavedAccent; Build = SavedBuild; Complexion = SavedComplexion;
    Eye = SavedEye; Head = SavedHead;
    Area = SavedArea; Facing = SavedFacing;
    Position = FVector2D(X,Y); PlayerGait = {}; Camera = Position;
    Flags = MoveTemp(SavedFlags); Cleared = MoveTemp(SavedCleared); Notes = MoveTemp(SavedNotes);
    WorldEnemyMemory=std::move(SavedEnemyMemory);ActiveWorldEngagement={};
    Combat.Unarmed=!Flags.Contains(TEXT("weapon"));Checkpoint.Unarmed=Combat.Unarmed;
    HasCharacter = true; Moving = false; Naming = false;
    DisplayHP = static_cast<float>(Combat.Player.Health);
    DisplayResource = static_cast<float>(Combat.Player.Resource);
    EnemyDisplayHP.Reset(); AnimationIndex = -1; AnimationTime = 0;
    ActiveEncounter.Empty(); ActiveTitle.Empty(); Dialogue.Empty(); Speaker.Empty(); DialogueTime = 0;
    CombatMenu = 0; Target = 0; CueIndex = -1; Cues.Reset(); FootstepTime = 0; EncounterCooldown = 2;
    if (Voice) Voice->Stop();
    ReturnScreen = EDemoScreen::Explore;
    SetScreen(EDemoScreen::Explore);
    Notify(TEXT("Journey restored. Two bars, one action, a way out."), 5);
    if(!Flags.Contains(TEXT("riot")))StartRiot();
    return true;
}

void AMaledictionHUD::SaveSettings()
{
    using namespace MaledictionSavePrivate;
    const TSharedRef<FJsonObject> Document = MakeShared<FJsonObject>();
    Document->SetNumberField(TEXT("version"), Version);
    Document->SetNumberField(TEXT("music"), FMath::Clamp(MusicVolume,0.f,1.f));
    Document->SetNumberField(TEXT("sfx"), FMath::Clamp(SFXVolume,0.f,1.f));
    Document->SetNumberField(TEXT("voice"), FMath::Clamp(VoiceVolume,0.f,1.f));
    Document->SetNumberField(TEXT("brightness"), FMath::Clamp(Brightness,.85f,1.5f));
    Document->SetBoolField(TEXT("reduced_motion"), ReducedMotion);
    Document->SetBoolField(TEXT("subtitles"), Subtitles);
    if (!WriteAtomic(SavePath(TEXT("malediction-settings.json")), Document))
        Notify(TEXT("Settings could not be saved to K:."), 5);
}

void AMaledictionHUD::LoadSettings()
{
    using namespace MaledictionSavePrivate;
    SettingsLoaded = true;
    TSharedPtr<FJsonObject> Document;
    if (!ReadDocument(SavePath(TEXT("malediction-settings.json")), Document)) return;
    int32 SavedVersion=0;
    double SavedMusic=0, SavedSFX=0, SavedVoice=0, SavedBrightness=1;
    bool SavedMotion=false, SavedSubtitles=true;
    if (!Integer(*Document,TEXT("version"),Version,Version,SavedVersion)
        || !Number(*Document,TEXT("music"),SavedMusic) || SavedMusic < 0 || SavedMusic > 1
        || !Number(*Document,TEXT("sfx"),SavedSFX) || SavedSFX < 0 || SavedSFX > 1
        || !Number(*Document,TEXT("voice"),SavedVoice) || SavedVoice < 0 || SavedVoice > 1
        || !Number(*Document,TEXT("brightness"),SavedBrightness) || SavedBrightness < .5 || SavedBrightness > 2
        || !Boolean(*Document,TEXT("reduced_motion"),SavedMotion)
        || !Boolean(*Document,TEXT("subtitles"),SavedSubtitles))
        return;
    MusicVolume = static_cast<float>(SavedMusic);
    SFXVolume = static_cast<float>(SavedSFX);
    VoiceVolume = static_cast<float>(SavedVoice);
    Brightness = FMath::Clamp(static_cast<float>(SavedBrightness),.85f,1.5f);
    ReducedMotion = SavedMotion; Subtitles = SavedSubtitles;
    UpdateMix();
}
