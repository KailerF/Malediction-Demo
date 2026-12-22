#pragma once
#include "CombatModel.h"

namespace Malediction
{
// The option counts deliberately mirror ArtReview/01-player-classes.png.
// Body shape and eye colour are properties of the approved male class design.
inline constexpr int AppearanceHeadCount=4,AppearanceToneCount=3,AppearanceClothCount=6;
struct AppearanceColor {float R,G,B;};
inline const char* AppearanceHeadName(ClassId Class,int Index)
{
    static const char* Names[3][4]={
        {"Tousled black","Swept silver","Long black","Bald"},
        {"Wolf I","Wolf II","Wolf III","Wolf IV"},
        {"Flowing silver","Hood and spectacles","Silver topknot","Hooded skull"}
    };
    return Index>=0&&Index<AppearanceHeadCount?Names[static_cast<int>(Class)][Index]:"";
}
inline const char* AppearanceToneName(ClassId Class,int Index)
{
    static const char* Names[3][3]={{"Porcelain","Rose pale","Ashen"},{"Brown","Charcoal","Silver"},{"Ivory","Ashen","Umber"}};
    return Index>=0&&Index<AppearanceToneCount?Names[static_cast<int>(Class)][Index]:"";
}
inline const char* AppearanceClothName(ClassId Class,int Index)
{
    static const char* Names[3][6]={
        {"Black","Oxblood","Ash","Slate","Wine","Midnight"},
        {"Black hide","Brown leather","Oxblood","Umber","Slate","Iron"},
        {"Black","Ash","Midnight","Verdigris","Antique gold","Plum"}
    };
    return Index>=0&&Index<AppearanceClothCount?Names[static_cast<int>(Class)][Index]:"";
}
inline AppearanceColor AppearanceToneColor(ClassId Class,int Index)
{
    static constexpr AppearanceColor Colors[3][3]={
        {{1,1,1},{1,.83f,.81f},{.76f,.82f,.90f}},
        {{1,1,1},{.53f,.60f,.66f},{1,.97f,.89f}},
        {{1,1,.95f},{.72f,.78f,.81f},{.67f,.54f,.46f}}
    };
    return Colors[static_cast<int>(Class)][Index>=0&&Index<AppearanceToneCount?Index:0];
}
inline AppearanceColor AppearanceClothColor(ClassId Class,int Index)
{
    static constexpr AppearanceColor Colors[3][6]={
        {{1,1,1},{1,.42f,.40f},{.68f,.70f,.74f},{.48f,.62f,.76f},{.73f,.36f,.49f},{.43f,.49f,.68f}},
        {{.55f,.58f,.62f},{1,.80f,.60f},{.88f,.38f,.33f},{.65f,.48f,.38f},{.45f,.60f,.70f},{.75f,.79f,.82f}},
        {{1,1,1},{.75f,.78f,.78f},{.43f,.53f,.75f},{.36f,.75f,.61f},{1,.76f,.36f},{.69f,.38f,.59f}}
    };
    return Colors[static_cast<int>(Class)][Index>=0&&Index<AppearanceClothCount?Index:0];
}
inline AppearanceColor AppearanceEyeColor(ClassId Class)
{
    return Class==ClassId::Vampire?AppearanceColor{1,.08f,.05f}:Class==ClassId::Werewolf?AppearanceColor{1,.63f,.035f}:AppearanceColor{.18f,.88f,.59f};
}
inline const char* AppearanceEyeName(ClassId Class)
{return Class==ClassId::Vampire?"Crimson":Class==ClassId::Werewolf?"Amber":"Grave green";}
inline const char* AppearanceHeadAtlas(ClassId Class)
{return Class==ClassId::Vampire?"vampire_heads_atlas":Class==ClassId::Werewolf?"werewolf_heads_atlas":"necromancer_heads_atlas";}
}
