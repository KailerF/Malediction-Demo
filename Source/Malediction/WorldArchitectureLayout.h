#pragma once
#include "AtlasLayout.h"
#include "WorldModel.h"
#include <algorithm>

// Presentation-only architectural texture trial. Source bands, wall geometry,
// cutaway height, caps and door gaps stay unchanged; native acceptance is separate.
namespace Malediction {
struct WorldArchitectureBand {
    const char* Texture;
    AtlasPixelRect Left;
    AtlasPixelRect Right;
    bool Split=false;
};
inline constexpr WorldArchitectureBand WorldArchitectureBands[6]={
    {"combat_cellblock",       {32,16,3808,1032},{32,16,3808,1032}},
    {"combat_cold_passage",    {32,16,3808,950}, {32,16,3808,950}},
    {"combat_vigil_room",      {32,16,3808,1000},{32,16,3808,1000}},
    {"combat_armory",          {32,16,3808,1032},{32,16,3808,1032}},
    {"combat_riot_gallery",    {32,16,1536,1000},{2304,16,3808,1000},true},
    {"combat_medical_chamber", {32,16,3808,1000},{32,16,3808,1000}}
};
struct WorldArchitectureSample {
    const char* Texture=nullptr;
    AtlasUV UV{};
    // X interval on South faces; Y interval on East faces. Left/Right mean
    // the beginning/end of the face quad, rather than compass directions.
    int RunStart=0,RunLength=0;
    bool Enabled=false;
    bool StructuralLeft=false,StructuralRight=false;
    bool PanelJoinLeft=false,PanelJoinRight=false;
};
inline bool ArchitectureSouthFace(const Room& R,int X,int Y) {
    return X>=0&&Y>=0&&X<R.Width&&Y<R.Height&&TileAt(R,X,Y)==Tile::Wall
        &&TileAt(R,X,Y+1)!=Tile::Wall;
}
inline bool ArchitectureEastFace(const Room& R,int X,int Y) {
    return X>=0&&Y>=0&&X<R.Width&&Y<R.Height&&TileAt(R,X,Y)==Tile::Wall
        &&TileAt(R,X+1,Y)!=Tile::Wall;
}
inline bool ArchitectureEastEligible(const Room& R,int Area,int X,int Y) {
    return X>0&&Y>0&&X<R.Width-1&&Y<R.Height-1
        &&!(Area==0&&X>=8&&X<=11&&Y>=7&&Y<=11)
        &&ArchitectureEastFace(R,X,Y);
}
inline WorldArchitectureSample SampleWorldArchitecture(
    const Room& R,int Area,int X,int Y,float VisibleHeightFraction=1.f,bool East=false) {
    WorldArchitectureSample S;
    if(Area<0||Area>=6)return S;
    int Start=East?Y:X,End=Start;
    if(East) {
        if(!ArchitectureEastEligible(R,Area,X,Y))return S;
        while(ArchitectureEastEligible(R,Area,X,Start-1))--Start;
        while(ArchitectureEastEligible(R,Area,X,End+1))++End;
    } else {
        // Preserve the reviewed South selection and all original UV values.
        if(!ArchitectureSouthFace(R,X,Y))return S;
        const bool AuthoredRow=Area==0?(Y==4||Y==14||Y==24||Y==32)
            :Area==1?(Y==4||Y==15||Y==24||Y==32)
            :Area==2?(Y==4||Y==14||Y==15||Y==24||Y==32)
            :Area==3?(Y==4||Y==14||Y==24||Y==32)
            :Area==4?(Y==4||Y==14||Y==15||Y==24||Y==32)
            :(Y==4||Y==13||Y==24||Y==32);
        if(!AuthoredRow)return S;
        while(ArchitectureSouthFace(R,Start-1,Y))--Start;
        while(ArchitectureSouthFace(R,End+1,Y))++End;
    }
    S.RunStart=Start;S.RunLength=End-Start+1;
    if(S.RunLength<4)return S;
    const auto& B=WorldArchitectureBands[Area];
    const int Coordinate=East?Y:X;
    const int Offset=Coordinate-Start,Panel=Offset/12,Cell=Offset%12;
    const bool Reverse=(Panel&1)!=0;
    const int VisualCell=Reverse?11-Cell:Cell;
    const bool Second=B.Split&&VisualCell>=6;
    const auto& P=Second?B.Right:B.Left;
    const int Cells=B.Split?6:12;
    const int Local=B.Split?VisualCell%6:VisualCell;
    const float Left=static_cast<float>(P.Left)+.5f;
    const float Span=static_cast<float>(P.Width())-1.f;
    const float U0=(Left+Span*(Reverse?Local+1:Local)/Cells)/3840.f;
    const float U1=(Left+Span*(Reverse?Local:Local+1)/Cells)/3840.f;
    const float Ratio=std::clamp(VisibleHeightFraction,0.f,1.f);
    const float Top=static_cast<float>(P.Top)+.5f;
    const float VH=static_cast<float>(P.Height())-1.f;
    S.Texture=B.Texture;S.Enabled=Ratio>0.f;
    S.UV={U0,(Top+VH*(1.f-Ratio))/2160.f,U1-U0,VH*Ratio/2160.f};
    S.StructuralLeft=Coordinate==Start;S.StructuralRight=Coordinate==End;
    S.PanelJoinLeft=B.Split&&Cell==6;
    S.PanelJoinRight=B.Split&&Cell==5;
    return S;
}
} // namespace Malediction
