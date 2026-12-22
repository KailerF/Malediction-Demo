// UI bounds: Tools/Inspect-UITextureAtlases.py; combat effects: original-alpha analysis.
// Bounds are left/top inclusive, right/bottom exclusive; source size 1254 square.
#pragma once
#include <cstring>

struct TextureRect { int Left, Top, Right, Bottom; constexpr int Width() const { return Right-Left; } constexpr int Height() const { return Bottom-Top; } };
inline constexpr int VisualTextureAtlasWidth=1254;
inline constexpr int VisualTextureAtlasHeight=1254;

inline constexpr TextureRect UIChromeTextureRects[16] = {
    {41, 69, 297, 313}, // 0 Panel
    {324, 159, 616, 244}, // 1 ButtonNormal
    {638, 159, 930, 244}, // 2 ButtonFocused
    {951, 159, 1242, 244}, // 3 ButtonDisabled
    {31, 442, 307, 505}, // 4 Divider
    {326, 440, 614, 505}, // 5 BarTrough
    {642, 443, 925, 504}, // 6 HealthFill
    {956, 443, 1236, 504}, // 7 BloodFill
    {25, 737, 306, 799}, // 8 RageFill
    {329, 737, 611, 800}, // 9 MagicFill
    {640, 628, 928, 904}, // 10 PortraitFrame
    {995, 661, 1198, 876}, // 11 RubySigil
    {89, 1010, 244, 1162}, // 12 Unchecked
    {398, 1010, 552, 1162}, // 13 Checked
    {690, 995, 875, 1167}, // 14 LeftArrow
    {1002, 995, 1188, 1167}, // 15 RightArrow
};

inline constexpr TextureRect UIItemsVFXTextureRects[16] = {
    {39, 35, 290, 303}, // 0 Dagger
    {351, 11, 614, 320}, // 1 Axe
    {675, 19, 927, 327}, // 2 Staff
    {972, 57, 1231, 312}, // 3 Crossbow
    {45, 326, 293, 626}, // 4 Bow
    {402, 351, 550, 595}, // 5 HealBottle
    {711, 354, 862, 601}, // 6 ResourceBottle
    {1011, 334, 1211, 619}, // 7 Keys
    {28, 652, 294, 927}, // 8 BloodStain
    {346, 699, 627, 880}, // 9 BloodSpray
    {641, 642, 930, 940}, // 10 Mist
    {965, 670, 1230, 915}, // 11 Dust
    {37, 1068, 308, 1145}, // 12 Shadow
    {337, 942, 615, 1236}, // 13 Magic
    {675, 940, 898, 1237}, // 14 Flame
    {965, 951, 1244, 1226}, // 15 Slash
};

inline constexpr TextureRect SocialMarkerTextureRects[16] = {
    {25, 86, 317, 302}, // 0 Cards
    {360, 78, 612, 322}, // 1 Tankard
    {698, 31, 869, 331}, // 2 RumBottle
    {963, 88, 1229, 325}, // 3 Coat
    {40, 343, 293, 627}, // 4 ExitDoor
    {375, 345, 562, 618}, // 5 PlayerRune
    {673, 347, 879, 627}, // 6 ThreatSkull
    {963, 350, 1218, 640}, // 7 PersonBust
    {25, 634, 307, 931}, // 8 RestCandles
    {359, 656, 595, 912}, // 9 CellKey
    {672, 642, 896, 912}, // 10 Compass
    {979, 679, 1229, 902}, // 11 CompleteTick
    {27, 972, 312, 1178}, // 12 RightArrow
    {376, 930, 578, 1214}, // 13 Lock
    {679, 929, 904, 1234}, // 14 Heart
    {975, 955, 1228, 1203}, // 15 BrokenChain
};

// Native generated source retained unchanged. Measured alpha>8 plus four-pixel padding.
inline constexpr TextureRect CombatEffectsTextureRects[4] = {
    {139, 286, 518, 454}, // 0 SpectralSkullBolt, points right
    {764, 167, 1127, 556}, // 1 Soulstorm
    {127, 909, 523, 978}, // 2 LongbowArrow, painted tip (518,944.5)
    {786, 898, 1120, 995}, // 3 CrossbowBolt, painted tip (1114,947)
};

// Selected native furniture: measured alpha>8 +4px. Floor pivots are source pixels.
inline constexpr TextureRect WorldDressingTextureRects[4] = {
    {213, 132, 429, 563}, // 0 Bookcase
    {783, 179, 1135, 594}, // 1 PrayerAltar
    {115, 821, 533, 1168}, // 2 SupplyStation
    {772, 777, 1161, 1160}, // 3 InfirmaryScreen
};
struct TextureFloorPivot { float X, Y; };
inline constexpr TextureFloorPivot WorldDressingFloorPivots[4] = {
    {321.f, 522.f}, // Bookcase footprint center
    {947.f, 536.f}, // Between altar supports; not the cloth hem
    {340.f, 1115.f}, // Whole supply-group footprint
    {974.f, 1126.f}, // Four screen feet; not the front-left foot
};
// New complete infirmary furnishings. Original RGBA retained without paint or
// shape substitution; source floor pivots sit between the supporting feet.
inline constexpr TextureRect InfirmaryFurnitureTextureRects[4] = {
    {48,75,598,606}, {654,75,1207,605},
    {119,632,554,1201}, {737,685,1111,1191},
};
inline constexpr TextureFloorPivot InfirmaryFurnitureFloorPivots[4] = {
    {322.f,448.f}, {930.f,448.f}, {335.f,1124.f}, {925.f,1115.f},
};

// Whole painted furnishings; alpha measurements and originals are retained in
// ArtReview/WorldLayoutRepair/Furniture. Pivots lie between the supporting feet.
inline constexpr TextureRect VigilFurnitureTextureRects[4] = {
    {21,46,578,627}, {679,46,1236,627},
    {131,710,525,1175}, {824,640,1044,1190},
};
inline constexpr TextureFloorPivot VigilFurnitureFloorPivots[4] = {
    {294.f,492.f}, {960.f,492.f}, {316.f,1075.f}, {928.f,1132.f},
};
inline constexpr TextureRect WorldFloorDetailsTextureRects[4] = {
    {12,182,645,479}, {662,49,1228,615},
    {26,658,631,1219}, {654,659,1226,1223},
};

inline const TextureRect* FindVisualTextureRect(const char* AtlasName,int Index) {
    if(!AtlasName || Index<0 || Index>=16) return nullptr;
    if(std::strcmp(AtlasName,"ui_chrome_atlas")==0) return &UIChromeTextureRects[Index];
    if(std::strcmp(AtlasName,"ui_items_vfx_atlas")==0) return &UIItemsVFXTextureRects[Index];
    if(std::strcmp(AtlasName,"social_marker_atlas")==0) return &SocialMarkerTextureRects[Index];
    if(std::strcmp(AtlasName,"combat_effects_atlas")==0) return Index<4 ? &CombatEffectsTextureRects[Index] : nullptr;
    if(std::strcmp(AtlasName,"world_dressing_atlas")==0) return Index<4 ? &WorldDressingTextureRects[Index] : nullptr;
    if(std::strcmp(AtlasName,"infirmary_furniture_v1")==0) return Index<4 ? &InfirmaryFurnitureTextureRects[Index] : nullptr;
    if(std::strcmp(AtlasName,"vigil_furniture_atlas")==0) return Index<4 ? &VigilFurnitureTextureRects[Index] : nullptr;
    if(std::strcmp(AtlasName,"world_floor_details_atlas")==0) return Index<4 ? &WorldFloorDetailsTextureRects[Index] : nullptr;
    return nullptr;
}
