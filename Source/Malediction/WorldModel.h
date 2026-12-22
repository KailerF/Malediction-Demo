#pragma once
#include "CombatModel.h"
#include <string>
#include <vector>

namespace Malediction
{
enum class Tile { Floor, Wall, Bars, Wood, Blood, Rubble, Ritual, Void };
enum class WorldFaction { Prisoners, Gaolers, Experiments, Cult, Unchained };
WorldFaction FactionForEnemy(EnemyKind kind);
bool OpposingWorldFactions(WorldFaction a,WorldFaction b);
inline constexpr int WorldLayoutVersion=4;
constexpr bool TileSupportsWalking(Tile tile) {
    return tile==Tile::Floor||tile==Tile::Wood||tile==Tile::Blood||tile==Tile::Rubble||tile==Tile::Ritual;
}
constexpr bool TileIsBuilt(Tile tile) {return TileSupportsWalking(tile)||tile==Tile::Wall||tile==Tile::Bars;}

struct Prop
{
    std::string Id;
    std::string Name;
    std::string Hint;
    float X = 0;
    float Y = 0;
    int AtlasCell = 0;
    bool Blocking = false;
    // Optional measured floor rectangle. Zero/zero retains the historical
    // .55 circular clearance for all existing furnishings.
    float HalfExtentX = 0;
    float HalfExtentY = 0;
};
struct Person
{
    std::string Id;
    std::string Name;
    std::string Line;
    float X = 0;
    float Y = 0;
    EnemyKind Kind = EnemyKind::Prisoner;
    int Variant = 0;
    int Behaviour = 0; // 0 idle, 1 cards, 2 drinking, 3 fighting, 4 fleeing, 5 praying.
    bool Hostile = false;
    WorldFaction Faction = WorldFaction::Prisoners;
    // Explicit reciprocal staging partner. These actors fight each other,
    // never join the same encounter simply because their posts are nearby.
    std::string OpponentId;
};
struct Encounter
{
    std::string Id;
    std::string Title;
    float X = 0;
    float Y = 0;
    std::vector<EnemyKind> Kinds;
    bool Optional = false;
    std::string PersonId; // Ambient hostile; same persistent ID as its Person.
};
struct Room
{
    std::string Name;
    std::string Subtitle;
    int Width = 54;
    int Height = 36;
    std::vector<Tile> Tiles;
    std::vector<Prop> Props;
    std::vector<Person> People;
    std::vector<Encounter> Encounters;
};

const std::vector<Room>& WorldRooms();
// Exact pre-footprint source layout, for validating and migrating legitimate
// old floor positions. Current valid coordinates must remain unchanged.
const std::vector<Room>& PreviousWorldRooms();
const std::vector<Room>& WorldRoomsAtVersion(int version);
Tile TileAt(const Room& room, int x, int y);
bool PropBlocksPosition(const Prop& prop,double x,double y,
                        double bodyHalfX=0,double bodyHalfY=0);
bool IsWalkable(const Room& room, int x, int y);
// Occupied auxiliary cells remain barred throughout the demo. The player's
// gate alone opens with its key and is controlled by riot_gate.
bool IsOpeningCellDoorway(int x,int y);
bool IsOccupiedCellInterior(int x,int y);
bool HostilePerson(const Person& person);
// The escaped runner appears only once the riot has opened the prison cells.
bool WorldPersonPresent(const Person& person, bool riotOccurred);
const Encounter* PersonEncounter(const Room& room, const Person& person);
// Version-one station placements only: repair a formerly valid floor position
// newly covered by a moved blocking furnishing. No arbitrary wall correction.
// Returns true only when a legitimate previous-layout floor point actually
// relocates. Current-valid or invalid-old positions leave output references
// unchanged. Closed Cellblock saves must belong to the player's starter cell.
bool MigratePreviousWorldPosition(const Room& currentRoom,double oldX,double oldY,bool cellOpen,
                                 double& migratedX,double& migratedY,int fromVersion=1);
bool MigrateLegacyStationPosition(const Room& room, double x, double y, bool cellGateOpen,
                                 double& migratedX, double& migratedY);
// Interaction rays cannot cross walls, bars, or closed gates. The final target
// furnishing itself is excluded, so its surface can still be examined.
bool HasInteractionLine(const Room& room,float fromX,float fromY,float toX,float toY,
                        bool cellGateOpen = false);
}
