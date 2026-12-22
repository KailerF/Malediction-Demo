#include "WorldModel.h"
#include "WorldFurnitureFootprint.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <queue>
#include <limits>
#include <functional>

namespace Malediction
{
namespace
{
bool InBounds(const Room& room, int x, int y)
{
    return x >= 0 && y >= 0 && x < room.Width && y < room.Height;
}
void Set(Room& room, int x, int y, Tile tile)
{
    if (InBounds(room, x, y)) room.Tiles[y * room.Width + x] = tile;
}
void Fill(Room& room, int left, int top, int right, int bottom, Tile tile)
{
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) Set(room, x, y, tile);
}
void Paint(Room& room, int left, int top, int right, int bottom, Tile tile)
{
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x)
            if (TileAt(room, x, y) == Tile::Floor) Set(room, x, y, tile);
}
void Outline(Room& room, int left, int top, int right, int bottom, Tile tile = Tile::Wall)
{
    for (int x = left; x <= right; ++x) { Set(room, x, top, tile); Set(room, x, bottom, tile); }
    for (int y = top; y <= bottom; ++y) { Set(room, left, y, tile); Set(room, right, y, tile); }
}
void Chamber(Room& room, int left, int top, int right, int bottom, bool northDoor)
{
    Outline(room, left, top, right, bottom);
    const int center = (left + right) / 2;
    for (int x = center - 1; x <= center + 1; ++x)
        Set(room, x, northDoor ? top : bottom, Tile::Floor);
}
void OpenBay(Room& room, int left, int top, int right, int bottom, bool northOpening)
{
    Outline(room, left, top, right, bottom);
    // A working apron or shallow alcove has a full open frontage, rather than
    // making every functional station another identical locked ward.
    Fill(room, left + 1, northOpening ? top : bottom,
         right - 1, northOpening ? top : bottom, Tile::Floor);
}
void Cell(Room& room, int left, int top, int right, int bottom, bool northDoor)
{
    Outline(room, left, top, right, bottom);
    const int barY = northDoor ? top : bottom;
    for (int x = left + 1; x < right; ++x) Set(room, x, barY, Tile::Bars);
    Set(room, (left + right) / 2, barY, Tile::Floor);
}
Room Base(const char* name, const char* subtitle)
{
    Room room;
    room.Name = name;
    room.Subtitle = subtitle;
    room.Tiles.assign(room.Width * room.Height, Tile::Floor);
    Outline(room, 0, 0, room.Width - 1, room.Height - 1);
    // Generous five-tile-wide connecting doors keep crowds and collisions clear.
    Fill(room, 0, 16, 5, 20, Tile::Floor);
    Fill(room, 49, 16, 53, 20, Tile::Floor);
    return room;
}
void AddProp(Room& room, const char* id, const char* name, const char* hint,
             float x, float y, int atlasCell, bool blocking = false)
{
    Prop prop;
    prop.Id = id; prop.Name = name; prop.Hint = hint; prop.X = x; prop.Y = y;
    prop.AtlasCell = atlasCell; prop.Blocking = blocking;
    room.Props.push_back(prop);
}
void Candle(Room& room, float x, float y)
{
    Prop candle;
    candle.Id = "candle_" + std::to_string(room.Props.size());
    candle.Name = "Guttering candle";
    candle.Hint = "The wick trembles. There is no wind down here.";
    candle.X = x; candle.Y = y; candle.AtlasCell = 0;
    room.Props.push_back(candle);
}
void AddPerson(Room& room, const char* name, const char* line, float x, float y,
               EnemyKind kind, int variant = 0, int behaviour = 0, bool friendly = false)
{
    Person person;
    auto Slug=[](const std::string& text) {
        std::string result;
        for(unsigned char c:text) {
            if(std::isalnum(c))result+=static_cast<char>(std::tolower(c));
            else if(!result.empty()&&result.back()!='_')result+='_';
        }
        if(!result.empty()&&result.back()=='_')result.pop_back();
        return result;
    };
    person.Id="npc_"+Slug(room.Name)+"_"+Slug(name);
    person.Name = name; person.Line = line; person.X = x; person.Y = y;
    person.Kind = kind; person.Variant = variant; person.Behaviour = behaviour;
    person.Faction=FactionForEnemy(kind);
    person.Hostile=!friendly&&(kind!=EnemyKind::Prisoner||behaviour==3);
    room.People.push_back(person);
}
void AddEncounter(Room& room, const char* id, const char* title, float x, float y,
                  std::vector<EnemyKind> kinds, bool optional = true)
{
    Encounter encounter;
    encounter.Id = id; encounter.Title = title; encounter.X = x; encounter.Y = y;
    encounter.Kinds = kinds; encounter.Optional = optional;
    room.Encounters.push_back(encounter);
}

Room Cellblock()
{
    Room room = Base("Cellblock", "I - THE LAST QUIET HAND");
    // A narrow two-by-three holding cell, with its furniture against the back
    // wall and a clear central approach to the existing key and locked gate.
    Cell(room, 8, 7, 11, 11, false);
    // The start cell has one doorway, closed by a removable blocking prop.
    Set(room, 9, 11, Tile::Floor);
    Chamber(room, 16, 4, 30, 14, false);
    Cell(room, 33, 4, 41, 14, false);
    Cell(room, 43, 4, 50, 14, false);
    Cell(room, 5, 24, 15, 32, true);
    Cell(room, 18, 24, 28, 32, true);
    Cell(room, 31, 24, 41, 32, true);
    Cell(room, 44, 24, 50, 32, true);
    Paint(room, 17, 5, 29, 13, Tile::Wood);
    Paint(room, 26, 18, 31, 20, Tile::Rubble);
    Paint(room, 35, 16, 38, 17, Tile::Blood);
    AddProp(room, "riot_gate", "Your cell gate", "The iron is locked. The gaolers hold the keys.", 9.5f, 11.5f, 4, true);
    AddProp(room, "cell_key", "The fallen gaoler's key", "Reach through the gate and take the iron key from his belt.", 9.5f, 12.5f, 7);
    // The presentation hides these bodies until the opening riot finishes.
    AddProp(room, "riot_corpse_brack", "Brack's remains", "The cards lie where his hand released them.", 19.5f, 11.5f, 7);
    AddProp(room, "riot_corpse_hobb", "Hobb's remains", "The spilled rum mingles with his blood.", 21.5f, 11.5f, 7);
    AddProp(room, "cell_cot", "Straw cot", "Your bed for the last twenty-seven nights. Something scratched your name beneath it.", 10.5f, 8.5f, 1, true);
    AddProp(room, "cell_journal", "A previous inmate's words", "WHEN THE BELLS STOP, KEEP LOW. The last line is pressed through the paper.", 9.5f, 8.5f, 3);
    AddProp(room, "guard_cards", "The gaolers' card table", "Greasy cards, copper coins, and spilled rum. A hand still lies unfinished.", 20.5f, 11.5f, 2, true);
    AddProp(room, "guard_rum", "Barrel of black rum", "The gaolers' private ration. Their laughter rolls down the cellblock.", 22.5f, 7.5f, 8, true);
    AddProp(room, "guard_book", "Duty ledger", "Medical deliveries: eleven received, none released. Signed by the Warden.", 27.5f, 8.5f, 3);
    AddProp(room, "broken_bars", "Twisted cell gate", "The bars have bent outward. No human prisoner could have done this.", 37.5f, 14.5f, 5);
    AddProp(room, "cot_east", "Deserted cot", "The blanket is still warm.", 45.5f, 7.5f, 1, true);
    AddProp(room, "cot_south", "Smashed cot", "The slats are cracked beneath the weight of a fallen prisoner.", 7.5f, 29.5f, 1, true);
    AddProp(room, "cell_body", "Unmoving prisoner", "His hand reaches toward a door that opened too late.", 24.5f, 28.5f, 7);
    AddProp(room, "cell_cart", "Overturned ration cart", "Thin broth darkens the stones.", 33.5f, 22.5f, 9, true);
    AddProp(room, "cell_supply", "Confiscated belongings", "Wedding rings, letters, and a child's carved bird.", 47.5f, 28.5f, 11, true);
    AddProp(room, "cell_mess_chest", "The gaolers' wager box", "Confiscated coins wait beside the rum.", 26.5f, 7.5f, 11, true);
    AddProp(room, "cell_mess_rack", "Duty batons", "The men play cards within arm's reach of their weapons.", 18.5f, 7.5f, 6, true);
    AddProp(room, "cell_gate_rack", "East watch weapons", "A small guard post watches the transport door.", 48.5f, 21.5f, 6, true);
    AddProp(room, "cell_gate_barrel", "Watch ration", "A water barrel stands beside the east watch post.", 50.5f, 22.5f, 8, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{10.5f,10.5f},{17.5f,6.5f},{28.5f,6.5f},
        {35.5f,6.5f},{48.5f,12.5f},{6.5f,27.5f},{26.5f,30.5f},{39.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Gaoler Brack", "Ha! Read them and weep, Hobb. Your rum's mine as well as your wages.", 19.5f, 11.5f, EnemyKind::Guard, 0, 1);
    AddPerson(room, "Gaoler Hobb", "Another round! Let the rats below hear us living well.", 21.5f, 11.5f, EnemyKind::Guard, 1, 2);
    AddPerson(room, "Gaoler Rusk", "QUIET, you cell rats! No one asked your opinion. Drink's wasted on the condemned!", 23.5f, 12.5f, EnemyKind::Guard, 2, 2);
    AddPerson(room, "The Listening Inmate", "Hear that? Beneath the laughter. Someone is dragging chains inside the walls.", 35.5f, 8.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Old Renn", "When the locks break, don't wait for me. I've run far enough.", 46.5f, 10.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Ink-fingered Prisoner", "I counted the guards. I never counted what they kept downstairs.", 10.5f, 27.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Bound Debtor", "My sentence was seven days. The calendar outside says seven years.", 22.5f, 27.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Whispering Inmate", "The tall one has no number. They stopped giving it names.", 35.5f, 27.5f, EnemyKind::Prisoner, 2, 5);
    AddPerson(room, "Young Deserter", "I can hold a door. I can't fight that thing.", 46.5f, 26.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Scrambling Prisoner", "The passage! Get to the cold passage before the next collapse!", 31.5f, 22.5f, EnemyKind::Prisoner, 1, 4);
    AddPerson(room, "Terrified Gaoler", "That wasn't a bell. That was the first gate hitting the ceiling.", 49.5f, 21.5f, EnemyKind::Guard, 1, 4);
    AddPerson(room, "Card-table Sentry", "No one leaves until the sergeant gives the word.", 26.5f, 11.5f, EnemyKind::Guard, 0);
    AddPerson(room, "Riot Sergeant", "Back in your cells! The cards can wait.", 24.5f, 9.5f, EnemyKind::Guard, 2);
    return room;
}

Room ColdPassage()
{
    Room room = Base("Cold Passage", "II - AN ARM TAKEN UP");
    // One long receiving/transport hall; its two loading doors lead into the
    // escape spine. A partial screen separates the clerk from chained cargo.
    Outline(room, 5, 4, 49, 15);
    Fill(room, 13, 15, 15, 15, Tile::Floor);
    Fill(room, 38, 15, 40, 15, Tile::Floor);
    Fill(room, 25, 5, 25, 12, Tile::Wall);
    Fill(room, 25, 8, 25, 10, Tile::Floor);
    Chamber(room, 5, 24, 23, 32, true);
    OpenBay(room, 29, 24, 49, 32, true);
    Paint(room, 13, 15, 17, 18, Tile::Blood);
    Paint(room, 34, 18, 38, 21, Tile::Rubble);
    Paint(room, 30, 5, 47, 12, Tile::Wood);
    AddProp(room, "corpse_weapon", "The dead courier", "A weapon lies beneath the courier's cloak. Take it before the rioters arrive.", 14.5f, 14.5f, 7);
    AddProp(room, "courier_note", "Bloodstained delivery order", "To the Medical Chamber: chain the subject twice. Do not expose it to the bells.", 16.5f, 14.5f, 3);
    AddProp(room, "passage_cart", "Splintered transport cart", "The cart's iron bands have snapped cleanly in two.", 20.5f, 22.5f, 9, true);
    AddProp(room, "passage_barrel_a", "Water barrel", "The drinking water tastes of rust.", 8.5f, 7.5f, 8, true);
    AddProp(room, "passage_barrel_b", "Water barrel", "A tiny handprint marks the damp wood.", 10.5f, 7.5f, 8, true);
    AddProp(room, "passage_desk", "Transport ledger", "Prisoners are listed by height and blood type instead of crime.", 18.5f, 7.5f, 3);
    AddProp(room, "passage_rack", "Seized weapons", "The finest pieces have already been carried away.", 31.5f, 7.5f, 6, true);
    AddProp(room, "passage_coffin", "Sealed transport coffin", "Something has clawed the lining from within.", 43.5f, 7.5f, 12, true);
    AddProp(room, "passage_cot", "Resting pallet", "A blanket covers a shape too long for the pallet.", 8.5f, 29.5f, 1, true);
    AddProp(room, "passage_body", "Fallen riot guard", "His pistol is empty. His key ring has been torn away.", 19.5f, 29.5f, 7);
    AddProp(room, "passage_chest", "Courier's strongbox", "The lock is shattered. Someone wanted the papers inside.", 40.5f, 28.5f, 11, true);
    AddProp(room, "passage_medical", "Abandoned stretcher", "The leather straps are cut, not unbuckled.", 16.5f, 29.5f, 13, true);
    AddProp(room, "passage_receiving_chest", "Incoming belongings", "The receiving clerk sorted prisoners' lives into boxes.", 16.5f, 7.5f, 11, true);
    AddProp(room, "passage_second_coffin", "Chained transport", "The medical seal is stamped on both ends.", 39.5f, 7.5f, 12, true);
    AddProp(room, "passage_second_cart", "Delivery trolley", "Its wheels track black water from the receiving bay.", 37.5f, 12.5f, 9, true);
    AddProp(room, "passage_triage_crate", "Triage supplies", "Clean cloth is kept beside the abandoned stretcher.", 20.5f, 26.5f, 11, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{6.5f,6.5f},{20.5f,6.5f},{30.5f,6.5f},
        {47.5f,6.5f},{14.5f,11.5f},{37.5f,11.5f},{10.5f,30.5f},{47.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Courtyard Messenger", "That courier carried whatever the gaolers seized. Check his cloak.", 11.5f, 14.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Pale Apothecary", "Take what keeps you alive. You can ask forgiveness in daylight.", 18.5f, 22.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Grieving Cellmate", "He got the gate open. Then someone put a knife in his back.", 17.5f, 14.5f, EnemyKind::Prisoner, 1, 5);
    AddPerson(room, "Escape Planner", "The infirmary chapel has a service key. The armory gate won't yield without it.", 8.5f, 10.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Hollow-eyed Runner", "No stairs. No windows. How far underground are we?", 19.5f, 10.5f, EnemyKind::Prisoner, 0, 4);
    AddPerson(room, "Staggering Experiment", "Bell... bell... make it stop...", 35.5f, 9.5f, EnemyKind::Undead, 1);
    AddPerson(room, "Sober Gaoler", "I told them to stop ringing it. They laughed at me.", 46.5f, 10.5f, EnemyKind::Guard, 2);
    AddPerson(room, "Dying Informant", "The medical wing isn't a hospital. It never was.", 12.5f, 28.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Freed Smuggler", "A riot is good cover. A monster is a poor accomplice.", 34.5f, 27.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Stone-faced Gaoler", "Stay back. I won't drag anyone to that chamber again.", 45.5f, 26.5f, EnemyKind::Guard, 1);
    AddPerson(room, "Fleeing Inmate", "Blood on the floor. Follow it or avoid it - I can't decide.", 42.5f, 26.5f, EnemyKind::Prisoner, 1, 4);
    AddPerson(room, "Transport Gaoler", "Those coffins belong to the medical wing. Stand aside.", 35.5f, 11.5f, EnemyKind::Guard, 0);
    AddPerson(room, "Chain-dragging Infected", "Unchain... unchain me...", 41.5f, 11.5f, EnemyKind::Infected, 1);
    AddEncounter(room, "passage_prisoner", "A desperate prisoner blocks the passage", 24.5f, 18.5f, {EnemyKind::Prisoner});
    AddEncounter(room, "passage_infected", "The fevered transport", 40.5f, 9.5f, {EnemyKind::Infected}, true);
    return room;
}

Room VigilRoom()
{
    Room room = Base("Vigil Room", "III - A SMALL MERCY");
    // The principal chapel is wider and deeper than the clerk's western study.
    // Below it, one shared care ward ends at a screened eastern crypt.
    Chamber(room, 5, 4, 23, 14, false);
    Chamber(room, 27, 4, 49, 15, false);
    Outline(room, 5, 24, 49, 32);
    Fill(room, 12, 24, 14, 24, Tile::Floor);
    Fill(room, 34, 24, 36, 24, Tile::Floor);
    Fill(room, 28, 25, 28, 31, Tile::Wall);
    Fill(room, 28, 27, 28, 29, Tile::Floor);
    Paint(room, 6, 5, 22, 13, Tile::Wood);
    Paint(room, 33, 7, 45, 11, Tile::Ritual);
    Paint(room, 29, 17, 31, 20, Tile::Ritual);
    Paint(room, 8, 26, 12, 29, Tile::Blood);
    AddProp(room, "service_key", "Service key", "An iron key rests on the vigil ledger. It opens the route to the armory.", 10.5f, 7.5f, 3);
    AddProp(room, "sanctuary", "A candle for the forgotten", "Rest here: restore Health and your class resource, replenish supplies, and save your progress.", 37.5f, 8.5f, 14);
    AddProp(room, "vigil_journal", "Warden's ledger", "Subject U survives every incision. The bells induce a violent response. Further trials authorized.", 8.5f, 7.5f, 3);
    AddProp(room, "vigil_table", "Chaplain's reading desk", "Borrowed sermons and prison ledgers lie open beside the library.", 18.5f, 9.5f, 3, true);
    AddProp(room, "vigil_barrel", "Chaplain Library", "Confiscated sermons and prison ledgers crowd the chaplain's shelves.", 21.5f, 6.5f, 8, true);
    AddProp(room, "vigil_offering", "Altar of Forgotten Names", "Names of the forgotten are carved beneath guttering candles.", 32.5f, 8.5f, 11, true);
    AddProp(room, "vigil_sigil", "An unfinished circle", "The chalk marks point inward, as if holding something down.", 39.5f, 9.5f, 14);
    AddProp(room, "vigil_coffin", "The chaplain's coffin", "The lid was nailed shut from both sides.", 45.5f, 7.5f, 12, true);
    AddProp(room, "vigil_cot", "Empty sickbed", "A fresh blanket. A brief kindness in a cruel place.", 8.5f, 29.5f, 1, true);
    AddProp(room, "vigil_stretcher", "Blood-dark stretcher", "Someone tried to carry two wounded men at once.", 19.5f, 28.5f, 13, true);
    AddProp(room, "vigil_medical_note", "A nurse's confession", "I hid what medicine I could. If you live, speak our names outside these walls.", 22.5f, 27.5f, 3);
    AddProp(room, "vigil_failed", "Anatomical coffin", "The occupant is moving. Its nameplate reads DISCHARGED.", 46.5f, 29.5f, 12, true);
    AddProp(room, "vigil_care_cot", "Care ward pallet", "A spare pallet waits beside the last medicine.", 12.5f, 29.5f, 1, true);
    AddProp(room, "vigil_care_chest", "Hidden medicines", "The attendants concealed these supplies from the gaolers.", 16.5f, 29.5f, 11, true);
    AddProp(room, "vigil_altar_book", "Book of names", "Every page is a list of men the prison forgot.", 35.5f, 8.5f, 3);
    AddProp(room, "vigil_ritual_coffin", "Sealed penitent", "The seal was painted recently. The scratching has not stopped.", 42.5f, 29.5f, 12, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{7.5f,6.5f},{22.5f,12.5f},{34.5f,7.5f},
        {40.5f,7.5f},{8.5f,26.5f},{20.5f,30.5f},{33.5f,30.5f},{47.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Brother Adel", "A candle can still be a sanctuary. Rest at the circle before you go on.", 37.5f, 11.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "One-eyed Clerk", "Take the service key. Its owner won't be needing it.", 12.5f, 11.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Repentant Gaoler", "They called this a vigil. We were just keeping watch over a slaughterhouse.", 20.5f, 11.5f, EnemyKind::Guard, 1, 5);
    AddPerson(room, "Candle Keeper", "One flame for every prisoner. I've run out of candles.", 34.5f, 11.5f, EnemyKind::Prisoner, 1, 5);
    AddPerson(room, "Silent Chaplain", "The ritual below was written by men who feared death more than sin.", 44.5f, 11.5f, EnemyKind::Acolyte, 0, 5);
    AddPerson(room, "Wounded Miller", "The dead keep getting up. The living keep falling down.", 11.5f, 27.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Bandaged Gaoler", "I pushed the table against the door. It lifted the table with one hand.", 20.5f, 26.5f, EnemyKind::Guard, 2);
    AddPerson(room, "Spent Apothecary", "Your draughts are strong. Use them before your strength is gone.", 18.5f, 27.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Huddled Inmate", "I know a prayer for sunlight. I can't remember what sunlight looks like.", 41.5f, 27.5f, EnemyKind::Prisoner, 1, 5);
    AddPerson(room, "Escaping Mason", "There are two locks ahead: an iron key for the armory and a lever for its gate.", 46.5f, 25.5f, EnemyKind::Prisoner, 0, 4);
    AddPerson(room, "Seal Keeper", "You cannot break a seal with stolen steel.", 40.5f, 11.5f, EnemyKind::Acolyte, 1, 5);
    AddPerson(room, "Failed Penitent", "Absolve... the pain...", 45.5f, 27.5f, EnemyKind::Undead, 0);
    AddEncounter(room, "vigil_guard", "A gaoler claims the service key", 24.5f, 18.5f, {EnemyKind::Guard});
    AddEncounter(room, "vigil_undead", "A discharged patient rises", 43.5f, 27.5f, {EnemyKind::Undead}, true);
    return room;
}

Room Armory()
{
    Room room = Base("Armory", "IV - THE WEIGHT OF IRON");
    // One long rack hall with two loading doors, above workshop and secure stores.
    Outline(room,5,4,49,14);
    Fill(room,13,14,15,14,Tile::Floor);
    Fill(room,38,14,40,14,Tile::Floor);
    Chamber(room, 5, 24, 23, 32, true);
    OpenBay(room, 29, 24, 49, 32, true);
    Paint(room, 6, 5, 48, 13, Tile::Wood);
    Paint(room, 30, 24, 48, 31, Tile::Wood);
    Paint(room, 12, 17, 16, 20, Tile::Blood);
    Paint(room, 31, 20, 35, 22, Tile::Rubble);
    AddProp(room, "armory_chest", "The gaolers' reserve", "Supplies and a better grip for your stolen weapon. The brass label reads EMERGENCY USE ONLY.", 15.5f, 9.5f, 11, true);
    AddProp(room, "armory_lever", "Counterweight lever", "Pull the lever to lift the iron gate into the riot gallery.", 44.5f, 22.5f, 10);
    AddProp(room, "armory_rack_a", "Dagger rack", "Fine steel taken from fine people. Nothing here was issued honestly.", 8.5f, 7.5f, 6, true);
    AddProp(room, "armory_rack_b", "Axe rack", "The heaviest axe bears a prisoner's initials.", 12.5f, 7.5f, 6, true);
    AddProp(room, "armory_rack_c", "Occult implements", "A confiscated staff hums softly against its iron bracket.", 19.5f, 7.5f, 6, true);
    AddProp(room, "armory_desk", "Confiscation book", "No entry records what happened to the owners.", 21.5f, 11.5f, 3);
    AddProp(room, "armory_rack_d", "Crossbow rack", "Every bolt is marked with the warden's seal.", 33.5f, 7.5f, 6, true);
    AddProp(room, "armory_barrel", "Oil barrel", "Lamp oil leaks into the cracks. One spark would end this room.", 46.5f, 7.5f, 8, true);
    AddProp(room, "armory_cart", "Weapons cart", "The cart is ready to supply a battle that has already been lost.", 43.5f, 11.5f, 9, true);
    AddProp(room, "armory_guard_body", "A torn gaoler", "His baton broke against something harder than iron.", 13.5f, 22.5f, 7);
    AddProp(room, "armory_lower_rack", "Training rack", "Wooden swords for prisoners who were never meant to win.", 8.5f, 28.5f, 6, true);
    AddProp(room, "armory_strongbox", "Pay strongbox", "Copper wages sit beside gold bribes.", 19.5f, 28.5f, 11, true);
    AddProp(room, "armory_gate_mark", "Raised armory grille", "A heavy chain leads to the counterweight lever.", 48.5f, 18.5f, 5);
    AddProp(room, "armory_workbench", "The keeper's bench", "The tools were used to sharpen blades and file shackles.", 34.5f, 28.5f, 3, true);
    AddProp(room, "armory_coffin", "A failed shipment", "The contents were returned from the medical wing with no explanation.", 46.5f, 29.5f, 12, true);
    AddProp(room, "armory_middle_rack", "Polearm rack", "Weapons are sorted by reach along the same loading hall.", 26.5f, 7.5f, 6, true);
    AddProp(room, "armory_bolt_chest", "Bolt supply", "A crate of bolts sits beneath the crossbow racks.", 37.5f, 7.5f, 11, true);
    AddProp(room, "armory_workshop_rack", "Repair rack", "Damaged steel is brought down to the keeper's bench.", 38.5f, 28.5f, 6, true);
    AddProp(room, "armory_gate_supplies", "Gate watch stores", "The gate crew keeps its emergency supplies beside the lever.", 47.5f, 22.5f, 11, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{6.5f,6.5f},{22.5f,6.5f},{30.5f,6.5f},
        {47.5f,6.5f},{24.5f,11.5f},{38.5f,11.5f},{13.5f,30.5f},{42.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Armory Keeper", "I kept every blade sharp. Now I wish I'd broken them all.", 18.5f, 11.5f, EnemyKind::Guard, 0);
    AddPerson(room, "Chain-breaker", "The reserve chest is yours. Leave me the bolt cutters.", 10.5f, 11.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Freed Hunter", "A weapon is a promise. Decide what yours promises.", 32.5f, 11.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Rattled Quartermaster", "Pull the lever. The gate's too heavy for a dozen men.", 42.5f, 22.5f, EnemyKind::Guard, 1);
    AddPerson(room, "Wary Deserter", "I won't wear their colors again.", 46.5f, 11.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Angry Cobbler", "They took my knife. My cobbler's knife. Said I looked dangerous.", 12.5f, 27.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Hoarding Inmate", "One blade for the road. Two if the road is long.", 21.5f, 27.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Stitch-bound Soldier", "Orders... standing orders...", 39.5f, 27.5f, EnemyKind::Undead, 0);
    AddPerson(room, "Exhausted Gaoler", "You hear the gallery? They're still fighting each other while it hunts them.", 45.5f, 26.5f, EnemyKind::Guard, 2);
    AddPerson(room, "Fleeing Rifleman", "The tall one went east! East, through the medical gate!", 43.5f, 26.5f, EnemyKind::Prisoner, 2, 4);
    AddPerson(room, "Reserve Sentry", "Hands off the reserve. These blades belong to the watch.", 15.5f, 11.5f, EnemyKind::Guard, 2);
    AddPerson(room, "Occult Quartermaster", "The staff was seized for a reason. You will not take it back.", 35.5f, 11.5f, EnemyKind::Acolyte, 0);
    AddEncounter(room, "armory_undead", "The keeper's failed experiment", 27.5f, 18.5f, {EnemyKind::Undead});
    AddEncounter(room, "armory_guard", "A gaoler protects the stolen weapons", 39.5f, 9.5f, {EnemyKind::Guard}, true);
    return room;
}

Room RiotGallery()
{
    Room room = Base("Riot Gallery", "V - THE PRISON EATS ITS OWN");
    // The riot has broken open the wards. Opposing barricade aprons overlook
    // the escape lane; only the southern triage recess remains a closed room.
    OpenBay(room, 5, 4, 23, 15, false);
    Fill(room, 6, 15, 10, 15, Tile::Wall);
    Fill(room, 19, 15, 22, 15, Tile::Wall);
    Fill(room, 23, 9, 23, 14, Tile::Floor);
    OpenBay(room, 30, 4, 49, 14, false);
    Fill(room, 30, 9, 30, 13, Tile::Floor);
    OpenBay(room, 5, 24, 23, 32, true);
    Fill(room, 23, 25, 23, 31, Tile::Floor);
    Chamber(room, 30, 24, 49, 32, true);
    Paint(room, 6, 5, 22, 12, Tile::Wood);
    Paint(room, 31, 25, 48, 31, Tile::Wood);
    Paint(room, 12, 16, 19, 20, Tile::Blood);
    Paint(room, 25, 20, 30, 23, Tile::Rubble);
    Paint(room, 34, 15, 37, 18, Tile::Ritual);
    Paint(room, 41, 19, 44, 21, Tile::Blood);
    AddProp(room, "gallery_key", "Medical chamber key", "A massive iron key, warm despite the cold. Its bow is shaped like a stitched eye.", 47.5f, 22.5f, 3);
    AddProp(room, "gallery_cart", "Barricade cart", "Prisoners piled the cart high. It stopped a guard; it did not stop the monster.", 25.5f, 22.5f, 9, true);
    AddProp(room, "gallery_broken_gate", "Ripped iron gate", "The hinges are buried in the opposite wall.", 8.5f, 14.5f, 5);
    AddProp(room, "gallery_body_a", "A fallen rioter", "His fist is still clenched around a broken shackle.", 16.5f, 22.5f, 7);
    AddProp(room, "gallery_body_b", "A fallen gaoler", "Rum leaks from the same pocket as his blood.", 20.5f, 14.5f, 7);
    AddProp(room, "gallery_table", "A barricaded card table", "The gaolers' comforts have become the prisoners' shield.", 10.5f, 8.5f, 2, true);
    AddProp(room, "gallery_barrel", "Cracked rum barrel", "The smell of spilled spirits cannot hide the smoke.", 19.5f, 7.5f, 8, true);
    AddProp(room, "gallery_record", "Riot orders", "LETHAL FORCE AUTHORIZED. Underneath, another hand has written: On whom?", 21.5f, 11.5f, 3);
    AddProp(room, "gallery_sigil", "A binding seal", "The seal is incomplete. Its final stroke ends in a blood smear.", 38.5f, 9.5f, 14);
    AddProp(room, "gallery_coffin", "Experiment transport", "A chain trails from the open lid toward the medical wing.", 45.5f, 7.5f, 12, true);
    AddProp(room, "gallery_rack", "Makeshift weapons", "Table legs, scraps of iron, a stolen baton.", 8.5f, 28.5f, 6, true);
    AddProp(room, "gallery_cot", "The wounded corner", "The beds are full. The candles are nearly spent.", 42.5f, 29.5f, 1, true);
    AddProp(room, "gallery_medical", "Improvised surgery", "A prisoner's torn shirt serves as a bandage.", 34.5f, 29.5f, 13, true);
    AddProp(room, "gallery_chest", "Abandoned supplies", "Someone left this for whoever survived the gallery.", 46.5f, 29.5f, 11, true);
    AddProp(room, "gallery_north_barrier", "North barricade", "Crates cover the rioters' position without blocking the escape lane.", 10.5f, 14.5f, 11, true);
    AddProp(room, "gallery_south_barrier", "South barricade", "The gaolers piled their stores beside the overturned cart.", 28.5f, 22.5f, 11, true);
    AddProp(room, "gallery_triage_cot", "Triage pallet", "The wounded are gathered together, away from the fighting.", 38.5f, 29.5f, 1, true);
    AddProp(room, "gallery_exit_stores", "Medical watch ration", "The last watch post stands beside the medical key.", 49.5f, 22.5f, 8, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{7.5f,6.5f},{21.5f,6.5f},{32.5f,6.5f},
        {47.5f,6.5f},{12.5f,14.5f},{27.5f,22.5f},{15.5f,29.5f},{44.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Fighting Gaoler", "Drop it! Drop the iron, damn you!", 13.5f, 15.5f, EnemyKind::Guard, 0, 3);
    AddPerson(room, "Fighting Prisoner", "You had your laugh. Now move!", 16.5f, 15.5f, EnemyKind::Prisoner, 1, 3);
    AddPerson(room, "Cornered Gaoler", "I don't have the keys! They took the keys!", 20.5f, 22.5f, EnemyKind::Guard, 1, 3);
    AddPerson(room, "Shackle-swinging Inmate", "Out of my way!", 22.5f, 22.5f, EnemyKind::Prisoner, 2, 3);
    AddPerson(room, "Barricade Watcher", "The west is lost. The east still has a gate.", 13.5f, 10.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Wounded Card Player", "I was winning. Gods help me, that was what I thought when the wall broke.", 18.5f, 10.5f, EnemyKind::Guard, 2);
    AddPerson(room, "Frantic Acolyte", "The circle was sound. The stitches were sound. It should have obeyed!", 34.5f, 10.5f, EnemyKind::Acolyte, 0, 5);
    AddPerson(room, "Broken Attendant", "Do not ring the bell again. Whatever you do, don't ring it.", 45.5f, 10.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Gallery Surgeon", "Hold the candle steady. That's all I ask.", 34.5f, 27.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Bandaged Inmate", "Tell them I helped open the doors. Tell someone outside.", 42.5f, 27.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "Last Loyal Gaoler", "No one goes through that medical door. That was the order. It's still the order.", 45.5f, 22.5f, EnemyKind::Guard, 0);
    AddPerson(room, "Unshackled Debtor", "You look stronger. Whatever changed in you, keep it.", 40.5f, 27.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Running Son of the Gaol", "I know the way! I know it - I think I know it!", 9.5f, 22.5f, EnemyKind::Prisoner, 2, 4);
    AddPerson(room, "Feral Rioter", "No more chains! No more orders!", 18.5f, 22.5f, EnemyKind::Prisoner, 0, 3);
    AddPerson(room, "Warden's Enforcer", "The gallery stays sealed, even if I must bury you here.", 24.5f, 22.5f, EnemyKind::Guard, 2, 3);
    AddEncounter(room, "gallery_brawl", "Caught between gaoler and rioter", 24.5f, 18.5f, {EnemyKind::Guard, EnemyKind::Prisoner});
    AddEncounter(room, "gallery_acolyte", "The warden's last disciple", 39.5f, 18.5f, {EnemyKind::Acolyte});
    AddEncounter(room, "gallery_infected", "The forgotten experiment", 13.5f, 28.5f, {EnemyKind::Infected}, true);
    return room;
}

Room MedicalChamber()
{
    Room room = Base("Medical Chamber", "VI - THE UNCHAINED");
    // Operating alcoves open directly onto one ritual theatre. The continuous
    // rear morgue gallery has no fourth pair of ward doors or central divider.
    OpenBay(room, 5, 4, 20, 13, false);
    OpenBay(room, 33, 4, 49, 13, false);
    OpenBay(room, 5, 24, 49, 32, true);
    for(int y=10;y<=27;++y)for(int x=19;x<=34;++x) {
        const float dx=(x+.5f-27.f)/8.f,dy=(y+.5f-19.f)/9.f;
        if(dx*dx+dy*dy<=1.f&&TileAt(room,x,y)==Tile::Floor)Set(room,x,y,Tile::Ritual);
    }
    Paint(room, 23, 15, 30, 21, Tile::Blood);
    Paint(room, 35, 16, 40, 20, Tile::Rubble);
    AddProp(room, "boss_exit", "The surface stair", "Beyond the gate, a breath of cold air. The Unchained stands between you and dawn.", 48.0f, 18.0f, 15);
    AddProp(room, "medical_record", "Experiment U: final record", "The subject remembers the bell. It remembers the table. It remembers every face. We mistook silence for obedience.", 9.5f, 8.5f, 3);
    AddProp(room, "medical_table_a", "Operating table", "Leather straps have been torn from their rivets.", 16.5f, 8.5f, 13, true);
    AddProp(room, "medical_table_b", "Blood-dark operating table", "The table is too long for a human patient.", 38.5f, 8.5f, 13, true);
    AddProp(room, "medical_coffin_a", "Anatomical storage", "No names. Only measurements.", 46.5f, 8.5f, 12, true);
    AddProp(room, "medical_coffin_b", "Anatomical storage", "The lid has been pressed outward from inside.", 8.5f, 28.5f, 12, true);
    AddProp(room, "medical_coffin_c", "Unclaimed remains", "The prison's accounting ends here.", 17.5f, 28.5f, 12, true);
    AddProp(room, "medical_sigil", "Broken binding circle", "The final mark was scratched out by a hand large enough to cover your chest.", 27.5f, 25.5f, 14);
    AddProp(room, "medical_cart", "Discarded instrument cart", "Every tool was clean when the night began.", 36.5f, 28.5f, 9, true);
    AddProp(room, "medical_last_note", "The last physician's words", "If U wakes, leave the gate open. That is the only mercy left to offer.", 44.5f, 28.5f, 3);
    AddProp(room, "medical_guard_body", "A crushed gaoler", "His ring of keys is embedded in the stone beneath him.", 38.5f, 22.5f, 7);
    AddProp(room, "medical_broken_gate", "The experiment's cage", "No lock failed. The entire gate was torn loose.", 21.5f, 10.5f, 5);
    AddProp(room, "medical_clean_tools", "Screened Surgical Station", "A stained screen shields the surgeon's instruments from the ward.", 14.5f, 8.5f, 3, true);
    AddProp(room, "medical_patient_coffin", "Waiting subject", "A numbered coffin waits between the operating stations.", 42.5f, 8.5f, 12, true);
    AddProp(room, "medical_containment_chest", "Containment chains", "The spare chains are thicker than the gaolers' arms.", 13.5f, 28.5f, 11, true);
    AddProp(room, "medical_recovery_cot", "Empty recovery bed", "No one was expected to recover here.", 40.5f, 28.5f, 1, true);
    for (const auto& p : std::vector<std::pair<float, float>>{{7.5f,6.5f},{18.5f,6.5f},{35.5f,6.5f},
        {47.5f,6.5f},{22.5f,13.5f},{31.5f,13.5f},{22.5f,23.5f},{31.5f,23.5f},{12.5f,30.5f}}) Candle(room, p.first, p.second);
    AddPerson(room, "Fleeing Physician", "We made it hear the bell. We made it hurt. Why did we think it would forgive us?", 10.5f, 11.5f, EnemyKind::Prisoner, 0, 4);
    AddPerson(room, "Last Attendant", "It isn't hunting at random. It knows exactly who was in this room.", 17.5f, 11.5f, EnemyKind::Prisoner, 1);
    AddPerson(room, "Ashen Acolyte", "The warden promised us victory over death. He gave us this.", 37.5f, 11.5f, EnemyKind::Acolyte, 1, 5);
    AddPerson(room, "Trembling Experiment", "Open... door... please...", 45.5f, 11.5f, EnemyKind::Undead, 1);
    AddPerson(room, "Hiding Gaoler", "Don't tell it where I am. Please.", 12.5f, 27.5f, EnemyKind::Guard, 1);
    AddPerson(room, "The Chaplain's Patient", "There is air under that far door. Real air.", 16.5f, 30.5f, EnemyKind::Prisoner, 2);
    AddPerson(room, "Freed Subject", "I remember my name now. They couldn't take it forever.", 38.5f, 27.5f, EnemyKind::Undead, 0, 0, true);
    AddPerson(room, "Wounded Orderly", "When it raises its arms, brace yourself. The floor won't hold otherwise.", 44.5f, 30.5f, EnemyKind::Prisoner, 0);
    AddPerson(room, "The Last Runner", "If that gate opens, don't stop until you see the sky.", 46.5f, 23.5f, EnemyKind::Prisoner, 1, 4);
    AddPerson(room, "Sutured Orderly", "Subject transfer... resume...", 40.5f, 11.5f, EnemyKind::Undead, 0);
    AddPerson(room, "Containment Gaoler", "The lower cells are sealed. You are not taking me with you.", 15.5f, 26.5f, EnemyKind::Guard, 2);
    AddEncounter(room, "unbound", "The Unchained", 29.5f, 18.5f, {EnemyKind::Boss}, false);
    return room;
}
// Staged complete world-layout candidate. This file is inserted into the
// anonymous namespace in WorldModel.cpp; it is not an active game include.
void ResetFootprint(Room& room) {room.Tiles.assign(room.Width*room.Height,Tile::Void);}
void Carve(Room& room,int left,int top,int right,int bottom) {Fill(room,left,top,right,bottom,Tile::Floor);}
void CarveEllipse(Room& room,float cx,float cy,float rx,float ry) {
    for(int y=0;y<room.Height;++y)for(int x=0;x<room.Width;++x) {
        const float dx=(x+.5f-cx)/rx,dy=(y+.5f-cy)/ry;
        if(dx*dx+dy*dy<=1.f)Set(room,x,y,Tile::Floor);
    }
}
void FinishFootprint(Room& room) {
    // One masonry tile seals the built footprint. There are no giant blocks
    // of filled stone pretending to be unbuilt space. Existing internal walls,
    // iron panels and doorway cuts remain authoritative.
    const auto before=room.Tiles;
    for(int y=0;y<room.Height;++y)for(int x=0;x<room.Width;++x) {
        if(!TileSupportsWalking(before[y*room.Width+x]))continue;
        bool exposed=false;
        constexpr int directions[4][2]={{1,0},{-1,0},{0,1},{0,-1}};
        for(const auto& d:directions) {
            const int nx=x+d[0],ny=y+d[1];
            if(InBounds(room,nx,ny)&&before[ny*room.Width+nx]==Tile::Void)exposed=true;
        }
        if(exposed)Set(room,x,y,Tile::Wall);
    }
}
void MoveProp(Room& room,const char* id,float x,float y) {
    for(auto& prop:room.Props)if(prop.Id==id){prop.X=x;prop.Y=y;return;}
}
void MovePerson(Room& room,const char* name,float x,float y) {
    for(auto& person:room.People)if(person.Name==name){person.X=x;person.Y=y;return;}
}
void MoveEncounter(Room& room,const char* id,float x,float y) {
    for(auto& encounter:room.Encounters)if(encounter.Id==id){encounter.X=x;encounter.Y=y;return;}
}
void MoveCandles(Room& room,const std::vector<std::pair<float,float>>& points) {
    size_t index=0;for(auto& prop:room.Props)if(prop.AtlasCell==0&&index<points.size()){
        prop.X=points[index].first;prop.Y=points[index].second;++index;
    }
}
Room CompactCellblock() {
    Room room=Cellblock();ResetFootprint(room);
    Carve(room,0,15,53,21); // This area alone uses a central cell-row gallery.
    Carve(room,8,7,11,11);Carve(room,7,11,12,16);
    Carve(room,16,4,30,14);Carve(room,21,13,25,16);
    Carve(room,35,9,39,14);Carve(room,36,13,38,16);
    Carve(room,44,9,48,14);Carve(room,45,13,47,16);
    Carve(room,8,24,12,29);Carve(room,9,20,11,25);
    Carve(room,21,24,25,29);Carve(room,22,20,24,25);
    Carve(room,34,24,38,29);Carve(room,35,20,37,25);
    Carve(room,45,24,49,29);Carve(room,46,20,48,25);
    Carve(room,32,20,38,24);Carve(room,46,20,52,24);
    Cell(room,8,7,11,11,false);Set(room,9,11,Tile::Floor);
    Chamber(room,16,4,30,14,false);
    Cell(room,35,9,39,14,false);Cell(room,44,9,48,14,false);
    Cell(room,8,24,12,29,true);Cell(room,21,24,25,29,true);
    Cell(room,34,24,38,29,true);Cell(room,45,24,49,29,true);
    FinishFootprint(room);Paint(room,17,5,29,13,Tile::Wood);
    Paint(room,26,18,31,20,Tile::Rubble);Paint(room,35,16,38,17,Tile::Blood);
    MoveProp(room,"cot_east",45.5f,10.5f);MoveProp(room,"cot_south",9.5f,25.5f);
    MoveProp(room,"cell_supply",28.5f,7.5f); // Confiscation remains in gaoler custody.
    MovePerson(room,"The Listening Inmate",37.5f,11.5f);
    MovePerson(room,"Old Renn",46.5f,11.5f);
    MovePerson(room,"Scrambling Prisoner",34.5f,22.5f);
    AddProp(room,"cot_northwest","Holding pallet","A narrow straw pallet fills the back of the cell.",36.5f,10.5f,1,true);
    AddProp(room,"cot_middle_west","Debtor's pallet","Thin straw, a folded coat, and no room to pace.",22.5f,25.5f,1,true);
    AddProp(room,"cot_middle_east","Prayer pallet","The bedding is pushed against the rear wall.",35.5f,25.5f,1,true);
    AddProp(room,"cot_southeast","Deserter's pallet","The blanket is still tucked beneath the straw.",46.5f,25.5f,1,true);
    MoveCandles(room,{{10.5f,10.5f},{17.5f,6.5f},{28.5f,6.5f},{38.5f,12.5f},
        {47.5f,12.5f},{9.5f,26.5f},{24.5f,26.5f},{37.5f,26.5f}});
    return room;
}
Room CompactColdPassage() {
    Room room=ColdPassage();ResetFootprint(room);
    // The lower service passage bends twice. The receiving/transport hall is
    // a second, riskier route containing the optional weapon and cargo fights.
    Carve(room,0,15,18,21);Carve(room,12,18,16,25);
    Carve(room,5,24,23,32);Carve(room,22,25,30,29);
    Carve(room,29,24,49,32);Carve(room,40,18,46,27);
    Carve(room,43,15,53,21);
    Carve(room,5,4,49,15);Carve(room,12,14,16,18);Carve(room,37,14,45,20);
    Outline(room,5,4,49,15);Carve(room,13,15,15,15);Carve(room,38,15,40,15);
    Fill(room,25,5,25,12,Tile::Wall);Carve(room,25,8,25,10);
    Chamber(room,5,24,23,32,true);Carve(room,23,26,23,28);
    OpenBay(room,29,24,49,32,true);Carve(room,29,26,29,28);
    FinishFootprint(room);Paint(room,30,5,47,12,Tile::Wood);
    Paint(room,13,14,17,18,Tile::Blood);Paint(room,30,26,37,28,Tile::Rubble);
    MoveProp(room,"passage_cart",36.5f,26.5f);
    MovePerson(room,"Pale Apothecary",18.5f,26.5f);
    MoveEncounter(room,"passage_prisoner",23.5f,10.5f);
    return room;
}
Room CompactVigilRoom() {
    Room room=VigilRoom();ResetFootprint(room);
    // A real masonry memorial nave is the centre of circulation. Its altar
    // cluster leaves both a northern and a southern walking side.
    Carve(room,0,15,20,21);Carve(room,34,15,53,21);
    CarveEllipse(room,27,19,11,7);
    Carve(room,5,4,23,14);Carve(room,12,13,16,18);
    Carve(room,27,4,49,15);Carve(room,34,14,41,20);
    Carve(room,5,27,25,33);Carve(room,13,20,17,28);
    Carve(room,29,27,49,33);Carve(room,37,20,41,28);Carve(room,24,28,30,32);
    Chamber(room,5,4,23,14,false);Chamber(room,27,4,49,15,false);
    Chamber(room,5,27,25,33,true);Carve(room,25,29,25,31);
    Chamber(room,29,27,49,33,true);Carve(room,29,29,29,31);
    FinishFootprint(room);Paint(room,6,5,22,13,Tile::Wood);
    for(int y=12;y<=26;++y)for(int x=16;x<=38;++x)
        if(TileAt(room,x,y)==Tile::Floor)Set(room,x,y,Tile::Ritual);
    Paint(room,8,28,12,30,Tile::Blood);
    // Sanctuary is the single functional memorial altar. Its authored votive
    // rendering replaces the former duplicate blocking offering decoration.
    room.Props.erase(std::remove_if(room.Props.begin(),room.Props.end(),
        [](const Prop& prop){return prop.Id=="vigil_offering";}),room.Props.end());
    MoveProp(room,"sanctuary",27.5f,18.5f);
    MoveProp(room,"vigil_altar_book",24.5f,17.5f);
    // Occult work belongs with the optional sealed subjects in the crypt,
    // rather than duplicating the ordinary nave's memorial at the player.
    MoveProp(room,"vigil_sigil",39.5f,29.5f);
    AddProp(room,"vigil_pew_x_1","Memorial pew","The names cut into its oak are worn smooth by waiting hands.",21.5f,19.5f,1,true);
    room.Props.back().HalfExtentX=1.0f;room.Props.back().HalfExtentY=.28f;
    AddProp(room,"vigil_pew_y_1","Chancel pew","A narrow aisle leads past this bench to the memorial altar.",32.5f,19.5f,1,true);
    room.Props.back().HalfExtentX=.28f;room.Props.back().HalfExtentY=1.0f;
    MoveProp(room,"vigil_medical_note",22.5f,28.5f);
    MovePerson(room,"Brother Adel",27.5f,16.5f);MovePerson(room,"Candle Keeper",31.5f,18.5f);
    MovePerson(room,"Wounded Miller",10.5f,28.5f);MovePerson(room,"Bandaged Gaoler",20.5f,30.5f);
    MovePerson(room,"Spent Apothecary",18.5f,30.5f);MovePerson(room,"Huddled Inmate",40.5f,31.5f);
    MovePerson(room,"Escaping Mason",46.5f,31.5f);MovePerson(room,"Failed Penitent",44.5f,28.5f);
    MoveEncounter(room,"vigil_guard",18.5f,12.5f);MoveEncounter(room,"vigil_undead",43.5f,28.5f);
    MoveCandles(room,{{7.5f,6.5f},{22.5f,12.5f},{34.5f,7.5f},{40.5f,7.5f},
        {8.5f,28.5f},{22.5f,31.5f},{33.5f,30.5f},{47.5f,30.5f}});
    return room;
}
Room CompactArmory() {
    Room room=Armory();ResetFootprint(room);
    // The through-route follows the weapon aisles. Secure stores and the
    // loading/repair apron are side destinations rather than mandatory fights.
    Carve(room,0,15,18,21);Carve(room,12,13,16,25);
    Carve(room,5,4,49,14);Carve(room,37,13,41,18);Carve(room,37,15,53,21);
    Carve(room,5,24,23,32);Carve(room,29,24,49,32);Carve(room,35,20,50,25);
    Outline(room,5,4,49,14);Carve(room,13,14,15,14);Carve(room,38,14,40,14);
    Fill(room,25,5,25,9,Tile::Wall);
    Chamber(room,5,24,23,32,true);OpenBay(room,29,24,49,32,true);
    FinishFootprint(room);Paint(room,6,5,48,13,Tile::Wood);Paint(room,30,24,48,31,Tile::Wood);
    Paint(room,13,17,15,20,Tile::Blood);Paint(room,36,21,40,23,Tile::Rubble);
    MovePerson(room,"Armory Keeper",18.5f,6.5f);MovePerson(room,"Reserve Sentry",15.5f,6.5f);
    MovePerson(room,"Occult Quartermaster",35.5f,6.5f);
    MoveEncounter(room,"armory_undead",40.5f,26.5f);
    return room;
}
Room CompactRiotGallery() {
    Room room=RiotGallery();ResetFootprint(room);
    Carve(room,0,15,15,21);Carve(room,11,13,32,25);
    Carve(room,30,17,43,22);Carve(room,39,15,53,24);
    Carve(room,5,4,23,15);Carve(room,22,8,31,16);Carve(room,30,4,49,14);
    Carve(room,5,24,23,32);Carve(room,5,20,30,28);Carve(room,30,24,49,32);
    OpenBay(room,5,4,23,15,false);Fill(room,6,15,10,15,Tile::Wall);Fill(room,19,15,22,15,Tile::Wall);
    Carve(room,23,9,23,14);OpenBay(room,30,4,49,14,false);Carve(room,30,9,30,13);
    OpenBay(room,5,24,23,32,true);Carve(room,23,25,23,31);
    Chamber(room,30,24,49,32,true);
    FinishFootprint(room);Paint(room,6,5,22,12,Tile::Wood);Paint(room,31,25,48,31,Tile::Wood);
    Paint(room,12,16,19,20,Tile::Blood);Paint(room,25,20,30,23,Tile::Rubble);
    Paint(room,34,17,37,20,Tile::Ritual);Paint(room,41,19,44,21,Tile::Blood);
    MovePerson(room,"Feral Rioter",17.5f,6.5f);
    for(auto& person:room.People)if(person.Name=="Feral Rioter")person.Behaviour=0;
    MoveEncounter(room,"gallery_brawl",24.5f,12.5f);MoveEncounter(room,"gallery_acolyte",39.5f,11.5f);
    return room;
}
Room CompactMedicalChamber() {
    Room room=MedicalChamber();ResetFootprint(room);
    CarveEllipse(room,27,19,12,11);
    Carve(room,0,15,19,21);Carve(room,36,15,53,21);
    Carve(room,5,4,20,13);Carve(room,33,4,49,13);
    Carve(room,5,12,23,17);Carve(room,31,12,49,17);
    Carve(room,5,26,23,32);Carve(room,33,26,49,32);Carve(room,7,20,23,26);Carve(room,31,20,49,26);
    OpenBay(room,5,4,20,13,false);OpenBay(room,33,4,49,13,false);
    Chamber(room,5,26,23,32,true);Chamber(room,33,26,49,32,true);
    FinishFootprint(room);
    for(int y=8;y<=30;++y)for(int x=15;x<=39;++x) {
        const float dx=(x+.5f-27)/12.f,dy=(y+.5f-19)/11.f;
        if(dx*dx+dy*dy<=1.f&&TileAt(room,x,y)==Tile::Floor)Set(room,x,y,Tile::Ritual);
    }
    Paint(room,35,16,40,20,Tile::Rubble);
    MoveProp(room,"medical_broken_gate",19.5f,12.5f);
    return room;
}

void ApplyPrisonLogic(std::vector<Room>& rooms) {
    // The riot does not remotely unlock prisoners' doors. These six occupied
    // enclosures retain physical iron; only the player's separate key works.
    Room& cellblock=rooms[0];
    for(int y=0;y<cellblock.Height;++y)for(int x=0;x<cellblock.Width;++x)
        if(IsOpeningCellDoorway(x,y))Set(cellblock,x,y,Tile::Bars);
    for(size_t area=0;area<rooms.size();++area) {
        Room& room=rooms[area];
        room.Props.erase(std::remove_if(room.Props.begin(),room.Props.end(),[area](const Prop& prop) {
            return (area!=3&&prop.AtlasCell==6)||prop.Id=="broken_bars";
        }),room.Props.end());
        for(auto& encounter:room.Encounters) {
            if(encounter.Id=="gallery_brawl") {
                encounter.Title="A band of rioters holds the broken gallery";
                encounter.Kinds={EnemyKind::Prisoner,EnemyKind::Prisoner};
            } else if(encounter.Kinds.size()==1&&encounter.Kinds[0]==EnemyKind::Prisoner) {
                encounter.Kinds.push_back(EnemyKind::Prisoner);
                if(encounter.Id=="passage_prisoner")encounter.Title="Two desperate prisoners hold the receiving hall";
            } else if(encounter.Kinds.size()==1&&encounter.Kinds[0]==EnemyKind::Guard) {
                encounter.Kinds.push_back(EnemyKind::Guard);
                if(encounter.Id=="armory_guard")encounter.Kinds.push_back(EnemyKind::Guard);
            }
        }
    }
    auto Pair=[&](Room& room,const char* first,const char* second) {
        Person* a=nullptr;Person* b=nullptr;
        for(auto& person:room.People) {
            if(person.Name==first)a=&person;
            if(person.Name==second)b=&person;
        }
        if(a&&b&&OpposingWorldFactions(a->Faction,b->Faction)) {
            a->OpponentId=b->Id;b->OpponentId=a->Id;
            a->Behaviour=3;b->Behaviour=3;
        }
    };
    Pair(rooms[4],"Fighting Gaoler","Fighting Prisoner");
    Pair(rooms[4],"Cornered Gaoler","Shackle-swinging Inmate");
    // The existing chapel has adjoining care wards. Make their actual purpose
    // explicit without renaming the stable saved room identity or its index.
    rooms[2].Subtitle="III - THE CHAPLAIN'S INFIRMARY";
    for(auto& prop:rooms[2].Props) {
        if(prop.Id=="vigil_cot") {prop.Name="Infirmary sickbed";prop.Hint="A linen-covered sickbed in the chaplain's care ward. A clean bandage waits at its foot.";}
        if(prop.Id=="vigil_care_cot") {prop.Name="Convalescent bed";prop.Hint="A second bed stands beside the medicine cabinet, leaving a clear aisle for the attendants.";}
        if(prop.Id=="vigil_care_chest") {prop.Name="Infirmary medicine cabinet";prop.Hint="Bandages and draughts are stored beside the ward beds, under the attendants' care.";}
    }
}

void ApplyWorldPurposeAndFootprints(std::vector<Room>& rooms) {
    for(auto& room:rooms)for(auto& prop:room.Props) {
        // Existing pews already have their own measured oriented footprint.
        if(prop.AtlasCell!=1||!prop.Blocking||prop.HalfExtentX>0||prop.HalfExtentY>0)continue;
        const bool care=prop.Id=="vigil_cot"||prop.Id=="vigil_care_cot";
        const auto bounds=BedFloorBounds(care);
        prop.HalfExtentX=bounds.HalfX;prop.HalfExtentY=bounds.HalfY;
    }
    auto& armory=rooms[3];
    armory.Props.erase(std::remove_if(armory.Props.begin(),armory.Props.end(),
        [](const Prop& prop){return prop.AtlasCell==0;}),armory.Props.end());
    // First-sight stations follow the north wall, leaving the entire middle
    // passage open. These are complete furnishings with their own functions.
    AddProp(rooms[1],"receiving_intake_ledger","Receiving ledger","Prisoner numbers, arrival dates and transfers. The officer's signature is on the first page.",7.5f,16.5f,3,true);
    rooms[1].Props.back().HalfExtentX=.65f;rooms[1].Props.back().HalfExtentY=.60f;
    AddProp(rooms[1],"receiving_cargo_cask","Landing stores","Salt stains the cask hoops. Everything brought from the jetty passes this desk.",10.5f,16.5f,8,true);
    AddProp(rooms[4],"gallery_entry_barricade","Overturned supply cart","Prisoners dragged the supply cart across one side of the passage. There is still room to pass.",8.5f,16.5f,9,true);
    rooms[4].Props.back().HalfExtentX=.80f;rooms[4].Props.back().HalfExtentY=.62f;
    AddProp(rooms[4],"gallery_entry_fallen_gaoler","Fallen watchman","The prisoners broke the watch line here. His comrades have fallen back into the gallery.",10.5f,19.5f,7,false);
    Paint(rooms[4],8,17,10,17,Tile::Rubble);Paint(rooms[4],10,19,11,19,Tile::Blood);
    AddProp(rooms[5],"medical_entry_screen","Receiving screen","A privacy screen hides the examination station from new arrivals.",9.5f,16.5f,3,true);
    rooms[5].Props.back().HalfExtentX=.62f;rooms[5].Props.back().HalfExtentY=.62f;
    AddProp(rooms[5],"medical_entry_washstand","Ward wash station","Fresh water, a stained towel and an empty bowl. Vane's attendants washed their hands here.",6.5f,16.5f,3,true);
    rooms[5].Props.back().HalfExtentX=.55f;rooms[5].Props.back().HalfExtentY=.55f;
}

}

WorldFaction FactionForEnemy(EnemyKind kind) {
    switch(kind) {
        case EnemyKind::Guard:return WorldFaction::Gaolers;
        case EnemyKind::Prisoner:return WorldFaction::Prisoners;
        case EnemyKind::Acolyte:return WorldFaction::Cult;
        case EnemyKind::Boss:return WorldFaction::Unchained;
        default:return WorldFaction::Experiments;
    }
}
bool OpposingWorldFactions(WorldFaction a,WorldFaction b) {
    return (a==WorldFaction::Gaolers&&b==WorldFaction::Prisoners)
        ||(a==WorldFaction::Prisoners&&b==WorldFaction::Gaolers);
}

const std::vector<Room>& PreviousWorldRooms()
{
    static const std::vector<Room> rooms = [] {
        std::vector<Room> result={Cellblock(),ColdPassage(),VigilRoom(),Armory(),RiotGallery(),MedicalChamber()};
        for(Room& room:result)for(const Person& person:room.People)if(HostilePerson(person))
        {
            Encounter encounter;
            encounter.Id=person.Id;encounter.PersonId=person.Id;
            encounter.Title=person.Name+" stands against you";
            encounter.X=person.X;encounter.Y=person.Y;encounter.Kinds={person.Kind};encounter.Optional=true;
            room.Encounters.push_back(encounter);
        }
        return result;
    }();
    return rooms;
}
const std::vector<Room>& WorldRooms()
{
    static const std::vector<Room> rooms=[] {
        std::vector<Room> result={CompactCellblock(),CompactColdPassage(),CompactVigilRoom(),CompactArmory(),CompactRiotGallery(),CompactMedicalChamber()};
        ApplyPrisonLogic(result);
        ApplyWorldPurposeAndFootprints(result);
        for(Room& room:result)for(const Person& person:room.People)if(HostilePerson(person)) {
            Encounter encounter;encounter.Id=person.Id;encounter.PersonId=person.Id;
            encounter.Title=person.Name+" stands against you";encounter.X=person.X;encounter.Y=person.Y;
            encounter.Kinds={person.Kind};encounter.Optional=true;room.Encounters.push_back(encounter);
        }
        return result;
    }();
    return rooms;
}
const std::vector<Room>& WorldRoomsAtVersion(int version)
{
    if(version<=1)return PreviousWorldRooms();
    if(version>=WorldLayoutVersion)return WorldRooms();
    if(version==3) {
        // Preserve the precise previously shipped furniture/collision map.
        static const std::vector<Room> prior=[] {
            std::vector<Room> result={CompactCellblock(),CompactColdPassage(),CompactVigilRoom(),CompactArmory(),CompactRiotGallery(),CompactMedicalChamber()};
            ApplyPrisonLogic(result);return result;
        }();
        return prior;
    }
    // Revision two used the compact architecture with open auxiliary cells.
    // Keep that exact collision map, rather than validating its saves against
    // the much older broad-footprint revision-one rooms.
    static const std::vector<Room> compact={CompactCellblock(),CompactColdPassage(),CompactVigilRoom(),CompactArmory(),CompactRiotGallery(),CompactMedicalChamber()};
    return compact;
}

Tile TileAt(const Room& room, int x, int y)
{
    if (!InBounds(room, x, y)) return Tile::Wall;
    const std::size_t index = static_cast<std::size_t>(y * room.Width + x);
    return index < room.Tiles.size() ? room.Tiles[index] : Tile::Wall;
}
bool PropBlocksPosition(const Prop& prop,double x,double y,double bodyHalfX,double bodyHalfY)
{
    if(!prop.Blocking)return false;
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(bodyHalfX)||!std::isfinite(bodyHalfY)
        ||bodyHalfX<0||bodyHalfY<0||!std::isfinite(prop.X)||!std::isfinite(prop.Y)
        ||!std::isfinite(prop.HalfExtentX)||!std::isfinite(prop.HalfExtentY)
        ||prop.HalfExtentX<0||prop.HalfExtentY<0)return true;
    const double dx=x-prop.X,dy=y-prop.Y;
    if(prop.HalfExtentX==0&&prop.HalfExtentY==0)
        return dx*dx+dy*dy<.55*.55; // Preserve old circular gameplay clearance.
    if(prop.HalfExtentX<=0||prop.HalfExtentY<=0)return true;
    return std::abs(dx)<prop.HalfExtentX+bodyHalfX&&std::abs(dy)<prop.HalfExtentY+bodyHalfY;
}
bool IsWalkable(const Room& room, int x, int y)
{
    if (!InBounds(room, x, y)) return false;
    const Tile tile = TileAt(room, x, y);
    if (!TileSupportsWalking(tile)) return false;
    for (const Prop& prop : room.Props) {
        if(!prop.Blocking)continue;
        if(prop.HalfExtentX==0&&prop.HalfExtentY==0) {
            if(static_cast<int>(std::floor(prop.X))==x&&static_cast<int>(std::floor(prop.Y))==y)return false;
        }else if(PropBlocksPosition(prop,x+.5,y+.5))return false;
    }
    return true;
}
bool HostilePerson(const Person& person) { return person.Hostile; }
bool WorldPersonPresent(const Person& person, bool riotOccurred)
{
    return riotOccurred || person.Id != "npc_cellblock_scrambling_prisoner";
}
bool MigratePreviousWorldPosition(const Room& current,double x,double y,bool cellOpen,
                                 double& migratedX,double& migratedY,int fromVersion)
{
    const Room* previous=nullptr;
    for(const auto& room:WorldRoomsAtVersion(fromVersion))if(room.Name==current.Name)previous=&room;
    if(!previous||previous->Width!=current.Width||previous->Height!=current.Height)return false;
    auto Valid=[cellOpen](const Room& room,double px,double py) {
        if(!std::isfinite(px)||!std::isfinite(py)||px<=.4||py<=.4||px>=room.Width-.4||py>=room.Height-.4)return false;
        // Before escape, only a genuine position inside the player's holding
        // cell can be rescued. A legacy auxiliary cell is never a teleport
        // ticket across an iron lock, even if its old floor was in bounds.
        if(room.Name=="Cellblock"&&!cellOpen
            &&!(px-.19>=9&&px+.19<11&&py-.12>=8&&py+.12<11))return false;
        for(double dx:{-.19,.19})for(double dy:{-.12,.12})
            if(!TileSupportsWalking(TileAt(room,static_cast<int>(std::floor(px+dx)),static_cast<int>(std::floor(py+dy)))))return false;
        for(const auto& prop:room.Props)if(!(prop.Id=="riot_gate"&&cellOpen))
            if(PropBlocksPosition(prop,px,py,.19,.12))return false;
        return true;
    };
    const bool NewlyConfined=current.Name=="Cellblock"&&cellOpen
        &&IsOccupiedCellInterior(static_cast<int>(std::floor(x)),static_cast<int>(std::floor(y)));
    if(!Valid(*previous,x,y)||(Valid(current,x,y)&&!NewlyConfined))return false;
    auto ClearPath=[&](const Room& room,double ax,double ay,double bx,double by) {
        const int steps=std::max(1,static_cast<int>(std::ceil(std::hypot(bx-ax,by-ay)/.1)));
        for(int i=0;i<=steps;++i){const double t=static_cast<double>(i)/steps;
            if(!Valid(room,ax+(bx-ax)*t,ay+(by-ay)*t))return false;}
        return true;
    };
    auto Routes=[&](const Room& room,double sx,double sy) {
        const double infinity=std::numeric_limits<double>::infinity();
        std::vector<double> distance(room.Width*room.Height,infinity);
        using Node=std::pair<double,int>;
        std::priority_queue<Node,std::vector<Node>,std::greater<Node>> queue;
        const int startX=static_cast<int>(std::floor(sx)),startY=static_cast<int>(std::floor(sy));
        // A legitimate point can occupy the clear corner of a furnishing's
        // tile even when that tile's centre is blocked. Seed only centres
        // reached by an actual body-clear path from the original position.
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){const int tx=startX+dx,ty=startY+dy;
            if(tx<0||ty<0||tx>=room.Width||ty>=room.Height||!ClearPath(room,sx,sy,tx+.5,ty+.5))continue;
            const int n=ty*room.Width+tx;distance[n]=std::hypot(tx+.5-sx,ty+.5-sy);queue.push({distance[n],n});}
        constexpr int directions[4][2]={{1,0},{-1,0},{0,1},{0,-1}};
        while(!queue.empty()){const auto item=queue.top();queue.pop();if(item.first>distance[item.second])continue;
            const int tx=item.second%room.Width,ty=item.second/room.Width;
            for(const auto& d:directions){const int nx=tx+d[0],ny=ty+d[1];
                if(nx<0||ny<0||nx>=room.Width||ny>=room.Height||!ClearPath(room,tx+.5,ty+.5,nx+.5,ny+.5))continue;
                const int n=ny*room.Width+nx;const double next=item.first+1;
                if(next<distance[n]){distance[n]=next;queue.push({next,n});}
            }
        }
        return distance;
    };
    const auto oldRoutes=Routes(*previous,x,y);
    const bool starter=current.Name=="Cellblock"&&!cellOpen;
    const auto newRoutes=Routes(current,starter?9.5:4.5,starter?9.5:18.5);
    double bestRoute=std::numeric_limits<double>::infinity(),bestDistance=bestRoute,bestX=x,bestY=y;
    bool found=false;
    for(int ty=0;ty<current.Height;++ty)for(int tx=0;tx<current.Width;++tx){const int n=ty*current.Width+tx;
        if(!std::isfinite(oldRoutes[n])||!std::isfinite(newRoutes[n])||oldRoutes[n]>bestRoute+.000001)continue;
        auto Consider=[&](double px,double py) {
            if(!Valid(*previous,px,py)||!Valid(current,px,py))return;
            const double geometric=std::hypot(px-x,py-y);
            if(!found||oldRoutes[n]<bestRoute-.000001||(std::abs(oldRoutes[n]-bestRoute)<.000001&&geometric<bestDistance)){
                bestRoute=oldRoutes[n];bestDistance=geometric;bestX=px;bestY=py;found=true;}
        };
        Consider(std::clamp(x,tx+.2,tx+.8),std::clamp(y,ty+.13,ty+.87));
        for(double dx:{.2,.35,.5,.65,.8})for(double dy:{.15,.325,.5,.675,.85})Consider(tx+dx,ty+dy);
    }
    if(found){migratedX=bestX;migratedY=bestY;}
    return found;
}

bool MigrateLegacyStationPosition(const Room& room,double x,double y,bool cellGateOpen,
                                 double& migratedX,double& migratedY)
{
    if(!std::isfinite(x)||!std::isfinite(y))return false;
    auto Valid=[cellGateOpen](const Room& candidate,double px,double py) {
        if(px<=.4||py<=.4||px>=candidate.Width-.4||py>=candidate.Height-.4)return false;
        for(double dx:{-.19,.19})for(double dy:{-.12,.12}) {
            const Tile tile=TileAt(candidate,static_cast<int>(std::floor(px+dx)),static_cast<int>(std::floor(py+dy)));
            if(!TileSupportsWalking(tile))return false;
        }
        for(const Prop& prop:candidate.Props) {
            if(!prop.Blocking||(prop.Id=="riot_gate"&&cellGateOpen))continue;
            if(PropBlocksPosition(prop,px,py,.19,.12))return false;
        }
        return true;
    };
    if(Valid(room,x,y))return false;
    Room previous=room;
    bool coveredByMovedStation=false;
    for(Prop& prop:previous.Props) {
        float oldX=prop.X,oldY=prop.Y;
        if(room.Name=="Cellblock"&&prop.Id=="cell_gate_rack") {oldX=48.5f;oldY=7.5f;}
        else if(room.Name=="Cellblock"&&prop.Id=="cell_gate_barrel") {oldX=48.5f;oldY=10.5f;}
        else if(room.Name=="Medical Chamber"&&prop.Id=="medical_clean_tools") {oldX=12.5f;oldY=8.5f;}
        else continue;
        coveredByMovedStation=coveredByMovedStation||PropBlocksPosition(prop,x,y,.19,.12);
        prop.X=oldX;prop.Y=oldY;
    }
    if(!coveredByMovedStation||!Valid(previous,x,y))return false;
    double bestDistance=4.000001,bestX=x,bestY=y;
    bool found=false;
    for(int ix=-16;ix<=16;++ix)for(int iy=-16;iy<=16;++iy) {
        const double dx=ix*.125,dy=iy*.125,distance=dx*dx+dy*dy;
        const double px=x+dx,py=y+dy;
        if(distance<=0||distance>=bestDistance||!Valid(room,px,py))continue;
        if(!HasInteractionLine(previous,static_cast<float>(x),static_cast<float>(y),
            static_cast<float>(px),static_cast<float>(py),cellGateOpen))continue;
        bestDistance=distance;bestX=px;bestY=py;found=true;
    }
    if(found) {migratedX=bestX;migratedY=bestY;}
    return found;
}
bool IsOpeningCellDoorway(int x,int y)
{
    return (y==14&&(x==37||x==46))||(y==24&&(x==10||x==23||x==36||x==47));
}
bool IsOccupiedCellInterior(int x,int y)
{
    return (y>=10&&y<=13&&((x>=36&&x<=38)||(x>=45&&x<=47)))
        ||(y>=25&&y<=28&&((x>=9&&x<=11)||(x>=22&&x<=24)
            ||(x>=35&&x<=37)||(x>=46&&x<=48)));
}
const Encounter* PersonEncounter(const Room& room,const Person& person)
{
    for(const Encounter& encounter:room.Encounters)
        if(encounter.PersonId==person.Id&&!encounter.PersonId.empty())return &encounter;
    return nullptr;
}
bool HasInteractionLine(const Room& room,float fromX,float fromY,float toX,float toY,bool cellGateOpen)
{
    const float dx=toX-fromX,dy=toY-fromY;
    const float distance=std::sqrt(dx*dx+dy*dy);
    if(!std::isfinite(distance))return false;
    const int steps=std::max(1,static_cast<int>(std::ceil(distance/.16f)));
    for(int i=0;i<=steps;++i)
    {
        const float t=static_cast<float>(i)/steps,x=fromX+dx*t,y=fromY+dy*t;
        const Tile tile=TileAt(room,static_cast<int>(std::floor(x)),static_cast<int>(std::floor(y)));
        if(!TileSupportsWalking(tile))return false;
        for(const Prop& prop:room.Props)
        {
            if(!prop.Blocking||(cellGateOpen&&prop.Id=="riot_gate"))continue;
            // A blocking furnishing may be the thing being interacted with.
            const float tx=toX-prop.X,ty=toY-prop.Y;
            if(tx*tx+ty*ty<.01f)continue;
            if(PropBlocksPosition(prop,x,y))return false;
        }
    }
    return true;
}
}
