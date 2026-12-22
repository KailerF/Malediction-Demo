#pragma once

// Complete painted frames: selection and rigid source-pixel transforms only.
// These helpers never interpolate a pose, deform geometry, or resolve a turn.
#include "CombatAnimation.h"
#include "AtlasLayout.h"
#include "AppearanceBodyLayout.h"
#include "AppearanceLayout.h"
#include "CombatStageLayout.h"

namespace Malediction {
enum class AuthoredBankPurpose : unsigned char { Combat, Locomotion, Social, CompleteBody };
enum class AuthoredDirection : signed char { Any=-1, Front=0, East=1, Back=2, West=3 };
enum class AuthoredWorldAction : unsigned char { Idle, Walk, Talk, DealCards, Laugh, Drink, Pray, Shout, StandUp, TransferBottle, SetDownBottle, Run };
struct AuthoredDrinkFrame {
    CombatVertex Mouth{},Grip{},BottleLip{}; // Actual owned pixels in this complete painted pose.
    AtlasPixelRect BottleBounds{0,0,0,0}; // Physical vial; excludes its hand/body.
    bool Present=false,Contact=false,LipVisible=false,BottleVisible=false; // Occlusion is permitted only away from contact.
};
struct AuthoredFrame {
    AtlasFrameLayout Sprite{};
    AppearanceBodyFrame Appearance{};
    CombatVertex WeaponContact{}; // Actual painted material point, source pixels.
    bool HasWeaponContact=false;
    float EndFraction=1; // Exclusive frame end, except final1 includes the endpoint.
    AtlasPixelRect FaceRect{0,0,0,0}; // Optional measured retained-head face mask.
    CombatVertex SeatContact{}; // Optional measured hip/chair contact in source pixels.
    bool HasSeatContact=false;
    AtlasPixelRect FurMouthRect{0,0,0,0}; // Optional measured retained-source teeth/fang region.
    AtlasPixelRect FurEyeRect{0,0,0,0}; // Optional measured retained-source amber eye region.
    const AtlasPixelRect* SourcePatches=nullptr; // Disjoint original-pixel ownership; never resample/morph the body.
    unsigned SourcePatchCount=0; // Zero draws the complete Source rectangle as one rigid quad.
    const AtlasPixelRect* FurBodyRects=nullptr; // Exact exposed-fur regions; armour, coat and lapels excluded.
    unsigned FurBodyRectCount=0; // Zero preserves the historical brown-source material mask.
    AuthoredDrinkFrame Drink{}; // Appended: no inherited legacy hand/head attachment.
};
struct AuthoredDodgeClearance {
    bool Present=false;
    unsigned ClearFirstFrame=0,ClearFrameCount=0;
    float ClearBeginFraction=0,ClearEndFraction=0;
    float MaxSilhouetteHeightFraction=0,NeutralHeadHeightFraction=0;
};
struct AuthoredBank {
    const char* TextureName=nullptr;
    int TextureWidth=0,TextureHeight=0;
    AnimationId Animation=AnimationId::DaggerSlash;
    CombatAnimationContext Context{};
    bool Unarmed=false;
    const AuthoredFrame* Frames=nullptr;
    unsigned Count=0;
    bool MetadataReady=false; // Measured data available; does not claim visual acceptance.
    // Appended defaults preserve the original combat-bank initializer contract.
    AuthoredBankPurpose Purpose=AuthoredBankPurpose::Combat;
    AuthoredDirection Direction=AuthoredDirection::Any;
    AuthoredWorldAction WorldAction=AuthoredWorldAction::Idle;
    bool Civilian=false;
    float CycleSeconds=1; // World/social cycle; combat timing remains CombatClip.
    bool Looping=true; // False clamps a one-shot world/social action at its endpoints.
    bool RetainSourceHead0=true; // False uses the approved rigid head0 template too.
    int HeadVariant=-1; // -1 generic; 0..3 complete player body with that attached head.
    const char* BankName=nullptr; // Unique bank within a shared complete-body source texture.
    int RestFrame=-1; // Explicit neutral planted key; -1 means no authored idle claim.
    unsigned WalkFirstFrame=0,WalkFrameCount=0; // Legacy names: declared moving span for Walk or Run. Zero count is a historical Walk-only loop.
    float StrideTiles=0; // Measured travel per complete moving cycle; only Walk permits legacy zero calibration.
    float FurSourceFamilyGain=1; // Normalizes the complete attached source identity before selected fur tone.
    const char* FurMaskTexture=nullptr; // Linear source-sized technical mask: R body fur, G attached-head fur.
    const char* ClothMaskTexture=nullptr; // Linear source-sized R: dyeable garment, excluding protected equipment/straps/trim.
    bool DrinkEquipmentIndependent=false; // Exact-head player Drink only: weapons are holstered in this physical action.
    bool MixedNativeResolution=false; // NPC Combat only; generator requires source-hashed skull/torso calibration and lossless packing proof.
    AuthoredDodgeClearance Dodge{}; // Source-alpha clearance, relative to fixed body height; never inferred from action name.
};
struct AuthoredSelection {
    const AuthoredBank* Bank=nullptr;
    const AuthoredFrame* Frame=nullptr;
    unsigned Index=0;
    float Progress=0,StartFraction=0,EndFraction=0;
    explicit operator bool() const {return Bank&&Frame;}
};
bool ValidAuthoredFrame(const AuthoredFrame& frame,int textureWidth,int textureHeight);
unsigned AuthoredSourcePatchCount(const AuthoredFrame& frame);
const AtlasPixelRect& GetAuthoredSourcePatch(const AuthoredFrame& frame,unsigned index);
bool ValidAuthoredBank(const AuthoredBank& bank);
bool AuthoredBankMatchesHead(const AuthoredBank& bank,int headVariant);
bool AuthoredBankMatchesEquipment(const AuthoredBank& bank,bool unarmed);
struct AuthoredDrinkProjection {
    CombatVertex Mouth{},Grip{},BottleLip{},BottleMin{},BottleMax{};
    float HeadHeight=0;bool Valid=false,Contact=false,LipVisible=false,BottleVisible=false;
};
AuthoredDrinkProjection ProjectAuthoredDrink(const AuthoredSelection& selection,
    float footX,float footY,float height,bool mirrored=false);
bool AuthoredRetainsSourceHead(const AuthoredBank& bank,int headVariant);
const AuthoredBank* FindAuthoredBank(AnimationId id,const CombatAnimationContext& context,bool unarmed=false,int headVariant=0);
const AuthoredBank* FindAuthoredDodgeBank(const AuthoredBank* banks,unsigned count,
    const CombatAnimationContext& context,bool unarmed,int headVariant);
const AuthoredBank* FindAuthoredDodgeBank(const CombatAnimationContext& context,bool unarmed,int headVariant);
bool AuthoredDodgeClears(const AuthoredSelection& selection,float incomingHeightFraction);
const AuthoredBank* FindAuthoredWorldBank(const CombatAnimationContext& context,AuthoredDirection direction,
    AuthoredWorldAction action,bool unarmed=false,bool civilian=false,int headVariant=0);
const AuthoredBank* AuthoredBanks(unsigned& count);
const AuthoredBank* FindCompletePlayerBody(ClassId playerClass,int headVariant,bool unarmed);
const AuthoredBank* FindCompletePlayerBodyTexture(const char* textureName);
const char* AuthoredBankKey(const AuthoredBank& bank);
float AuthoredWalkStride(const AuthoredBank& bank);
float AuthoredLocomotionStride(const AuthoredBank& bank);
// A complete source family supplies both its real facing and its declared
// resting key. West may mirror East; Front/Back never use side-facing artwork.
struct AuthoredWorldSelection {
    AuthoredSelection Pose{};bool Mirrored=false;
    explicit operator bool() const {return static_cast<bool>(Pose);}
};
AuthoredSelection SelectAuthoredWalkFrame(const AuthoredBank& bank,float normalizedCycle);
AuthoredSelection SelectAuthoredLocomotionFrame(const AuthoredBank& bank,float normalizedCycle);
AuthoredSelection SampleAuthoredDistanceLocomotionBank(const AuthoredBank& bank,double acceptedDistance);
AuthoredWorldSelection SampleAuthoredLocomotion(const CombatAnimationContext& context,
    AuthoredDirection direction,bool moving,float seconds,double acceptedDistance=-1,
    bool unarmed=false,bool civilian=false,int headVariant=0);
// Explicit Run requires a real exact-identity bank. Missing Run never selects Walk.
// Idle retains the established same-facing canonical rest; entry/braking drawings
// are separate authored content, never generated by blending these selections.
AuthoredWorldSelection SampleAuthoredLocomotion(const CombatAnimationContext& context,
    AuthoredDirection direction,AuthoredWorldAction action,float seconds,double acceptedDistance=-1,
    bool unarmed=false,bool civilian=false,int headVariant=0);
// Gameplay chooses speed before collision, then samples only accepted travel.
// Missing Run is explicit and never accelerates the available walking artwork.
struct AuthoredTraversalIntent {
    bool MoveRequested=false,RunHeld=false; // RunHeld is the current Shift state, not a toggle.
    float StickMagnitude=0; // Radial movement-stick magnitude before normalization.
};
enum class AuthoredRunUnavailable : unsigned char { None,InvalidIdentity,MissingRunBank,MissingCanonicalRest };
struct AuthoredTraversalDecision {
    AuthoredWorldAction Action=AuthoredWorldAction::Idle;
    const AuthoredBank* MovingBank=nullptr;
    AuthoredWorldSelection Rest{};
    bool Mirrored=false,RunRequested=false,RunAvailable=false,MissingRun=false;
    float SpeedScale=1;
    AuthoredRunUnavailable Unavailable=AuthoredRunUnavailable::None;
};
struct AuthoredTraversalState {
    const AuthoredBank* ActiveBank=nullptr;
    bool Mirrored=false,WasMoving=false,HasDistance=false;
    double OriginDistance=0,LastDistance=0;
};
bool AuthoredRunIntent(bool runHeld,float stickMagnitude);
AuthoredTraversalDecision ResolveAuthoredTraversal(const AuthoredBank* banks,unsigned count,
    const CombatAnimationContext& context,AuthoredDirection direction,const AuthoredTraversalIntent& intent,
    bool unarmed=true,int headVariant=0);
AuthoredTraversalDecision ResolveAuthoredTraversal(const CombatAnimationContext& context,
    AuthoredDirection direction,const AuthoredTraversalIntent& intent,bool unarmed=true,int headVariant=0);
// A stop/collision selects the existing same-facing canonical rest. Starting a
// bank begins its first real moving key; this is not authored entry/braking art.
AuthoredWorldSelection AdvanceAuthoredTraversal(const AuthoredTraversalDecision& decision,
    AuthoredTraversalState& state,bool acceptedMotion,double acceptedDistance);
AuthoredSelection SelectAuthoredFrame(const AuthoredBank& bank,float normalizedProgress);
AuthoredSelection SampleAuthoredCombat(AnimationId id,const CombatAnimationContext& context,float elapsed,
                                      bool unarmed=false,bool reducedMotion=false,int headVariant=0);
AuthoredSelection SampleAuthoredWorld(const CombatAnimationContext& context,AuthoredDirection direction,
    AuthoredWorldAction action,float seconds,bool unarmed=false,bool civilian=false,int headVariant=0);
AuthoredSelection SampleAuthoredWorldBank(const AuthoredBank& bank,float seconds);
CombatMotion AuthoredWorldMotion(const AuthoredSelection& selection);
// Explicit East/West combat art faces the opposing side of the stage. Any
// preserves a bank whose source was already drawn in its combat direction.
bool AuthoredCombatMirrored(const AuthoredBank& bank);
CombatMotion SampleAuthoredMotion(const AuthoredSelection& selection,AnimationId id,const CombatAnimationContext& context,
                                 float elapsed,bool reducedMotion=false);
// Returned coordinates are canvas/virtual-screen pixels, Y down. The only
// body transforms are fixed scale, optional mirror, and ground translation.
CombatVertex AuthoredBodyPoint(const AuthoredFrame& frame,float sourceX,float sourceY,
                              float footX,float footY,float height,float widthScale=1,bool flip=false);
CombatVertex AuthoredHeadPoint(const AuthoredFrame& frame,const AppearanceHeadFrame& head,
                              float sourceX,float sourceY,float footX,float footY,float height,
                              float widthScale=1,bool flip=false);
CombatStageContact ResolveAuthoredStageContact(const CombatStageLayout& stage,const CombatStageActor& actor,
    const CombatStageActor& target,AnimationId id,const AuthoredFrame& impactFrame,const CombatMotion& impactMotion,bool mirrored=false);
} // namespace Malediction
