#pragma once
#include "WorldModel.h"
#include <cmath>
#include <cstring>

namespace Malediction {
// Inclusive collision-wall outlines copied from the authored WorldModel rooms.
// This is presentation metadata: it neither changes a tile nor opens a gate.
struct WorldInteriorBounds {
    int Area;
    const char* Name;
    int Left, Top, Right, Bottom;
    bool Elliptical=false;
};
inline constexpr WorldInteriorBounds WorldInteriors[] = {
    {0,"Holding cell",8,7,11,11},
    {0,"Guard mess",16,4,30,14},
    {0,"Northwest holding cell",35,9,39,14},
    {0,"Northeast holding cell",44,9,48,14},
    {0,"Southwest holding cell",8,24,12,29},
    {0,"Debtor holding cell",21,24,25,29},
    {0,"Prayer holding cell",34,24,38,29},
    {0,"Deserter holding cell",45,24,49,29},
    {0,"Ration landing",32,20,38,24},
    {0,"East watch landing",46,20,52,24},
    {1,"Receiving clerk hall",5,4,25,15},
    {1,"Chained transport hall",25,4,49,15},
    {1,"Transport triage",5,24,23,32},
    {1,"Receiving bay",29,24,49,32},
    {1,"Bent service connector",22,25,30,29},
    {2,"Chaplain study",5,4,23,14},
    {2,"Vigil chancel",27,4,49,15},
    {2,"Care ward",5,27,25,33},
    {2,"Screened crypt",29,27,49,33},
    {2,"Ward service connector",24,28,30,32},
    {2,"Memorial nave",16,12,38,26,true},
    {3,"Weapons gallery",5,4,49,14},
    {3,"Quartermaster stores",5,24,23,32},
    {3,"Repair workshop",29,24,49,32},
    {3,"Armory loading apron",35,20,50,25},
    {4,"North barricade front",5,4,23,15},
    {4,"Broken containment front",30,4,49,14},
    {4,"Riot marshalling apron",5,24,23,32},
    {4,"Riot triage recess",30,24,49,32},
    {5,"Operating alcove",5,4,20,13},
    {5,"Mortuary alcove",33,4,49,13},
    {5,"Rear morgue",5,26,23,32},
    {5,"Recovery gallery",33,26,49,32},
    {5,"Ritual theatre",15,8,39,30,true}
};
inline constexpr int WorldInteriorCount = sizeof(WorldInteriors)/sizeof(WorldInteriors[0]);

struct WorldInteriorStructuralSupport {
    int Area;
    const char* InteriorName;
    int X,Y;
    const char* Purpose;
};
// Curved raster boundaries have many one-tile run ends. Those are ordinary
// continuous masonry, not doorway columns. Preserve only these actual joins
// to the neighbouring crypt/recovery approach; cell/rectangular jambs retain
// their separate policy below.
inline constexpr WorldInteriorStructuralSupport WorldInteriorStructuralSupports[] = {
    {2,"Memorial nave",36,22,"West jamb of the crypt approach"},
    {5,"Ritual theatre",32,28,"Arc junction with recovery-gallery masonry"}
};

struct WorldInteriorCutawaySelection {
    int Index = -1;
    float Reveal = 0; // 1 while inside; smooth fade over one tile outside a door.
    bool DoorwayApron = false;
    explicit operator bool() const { return Index>=0 && Index<WorldInteriorCount && Reveal>0; }
};

inline const WorldInteriorBounds* WorldInteriorAt(int Index) {
    return Index>=0 && Index<WorldInteriorCount ? &WorldInteriors[Index] : nullptr;
}

namespace WorldInteriorCutawayDetail {
inline bool Contains(const WorldInteriorBounds& B,float X,float Y) {
    if(!B.Elliptical)return X>=B.Left+1&&X<B.Right&&Y>=B.Top+1&&Y<B.Bottom;
    const float RX=(B.Right-B.Left)*.5f,RY=(B.Bottom-B.Top)*.5f;
    const float DX=(X-(B.Left+B.Right)*.5f)/RX,DY=(Y-(B.Top+B.Bottom)*.5f)/RY;
    return DX*DX+DY*DY<=1.f;
}
inline bool FloorClear(const Room& R,int Area,float X,float Y,bool Riot,bool CellOpen) {
    if(!std::isfinite(X)||!std::isfinite(Y)||X<0||Y<0||X>=R.Width||Y>=R.Height)return false;
    const int TX=static_cast<int>(std::floor(X)),TY=static_cast<int>(std::floor(Y));
    const Tile T=TileAt(R,TX,TY);
    if(!TileSupportsWalking(T))return false;
    if(Area==0&&!Riot&&IsOpeningCellDoorway(TX,TY))return false;
    for(const Prop& P:R.Props) {
        if(!P.Blocking||(P.Id=="riot_gate"&&CellOpen))continue;
        if(PropBlocksPosition(P,X,Y,.19,.12))return false;
    }
    return true;
}
inline float ApronReveal(float Depth) {
    if(Depth<0)Depth=0;
    if(Depth>=1)return 0;
    return 1-Depth*Depth*(3-2*Depth);
}
}

inline WorldInteriorCutawaySelection SelectWorldInteriorCutaway(
    const Room& R,int Area,float PX,float PY,bool Riot,bool CellOpen) {
    WorldInteriorCutawaySelection Selected;
    if(Area<0||Area>=6||!WorldInteriorCutawayDetail::FloorClear(R,Area,PX,PY,Riot,CellOpen))return Selected;
    // Interior ownership wins over a neighbouring chamber's doorway apron.
    for(int I=0;I<WorldInteriorCount;++I) {
        const auto& B=WorldInteriors[I];
        if(B.Area==Area&&WorldInteriorCutawayDetail::Contains(B,PX,PY))
            return {I,1,false};
    }
    // Read the actual boundary tiles rather than assuming all outlined rooms
    // have centered doors. Open bays and partial internal dividers use this too.
    for(int I=0;I<WorldInteriorCount;++I) {
        const auto& B=WorldInteriors[I];if(B.Area!=Area)continue;
        auto Consider=[&](int X,int Y,float Depth) {
            if(!WorldInteriorCutawayDetail::FloorClear(R,Area,X+.5f,Y+.5f,Riot,CellOpen))return;
            const float Reveal=WorldInteriorCutawayDetail::ApronReveal(Depth);
            if(Reveal>Selected.Reveal)Selected={I,Reveal,true};
        };
        if(PX>=B.Left+1&&PX<B.Right) {
            const int X=static_cast<int>(std::floor(PX));
            if(PY>=B.Top-1&&PY<B.Top+1)Consider(X,B.Top,static_cast<float>(B.Top)-PY);
            if(PY>=B.Bottom&&PY<B.Bottom+2)Consider(X,B.Bottom,PY-(B.Bottom+1.f));
        }
        if(PY>=B.Top+1&&PY<B.Bottom) {
            const int Y=static_cast<int>(std::floor(PY));
            if(PX>=B.Left-1&&PX<B.Left+1)Consider(B.Left,Y,static_cast<float>(B.Left)-PX);
            if(PX>=B.Right&&PX<B.Right+2)Consider(B.Right,Y,PX-(B.Right+1.f));
        }
    }
    return Selected;
}

// Broad front-facing masonry can shorten even at a jamb/corner. The renderer
// keeps a separate narrow textured post there, rather than a whole-tile tower.
inline bool ShouldLowerWorldInteriorFace(const Room& R,int Area,
    const WorldInteriorCutawaySelection& Selected,int X,int Y) {
    const auto* B=WorldInteriorAt(Selected.Index);
    if(!Selected||!B||B->Area!=Area||TileAt(R,X,Y)!=Tile::Wall)return false;
    if(B->Elliptical) {
        // Curved rooms use actual one-tile masonry around the built footprint.
        // Never lower an internal wall belonging to an overlapping alcove.
        if(!WorldInteriorCutawayDetail::Contains(*B,X+.5f,Y+.5f))return false;
        const bool Exterior=TileAt(R,X-1,Y)==Tile::Void||TileAt(R,X+1,Y)==Tile::Void
            ||TileAt(R,X,Y-1)==Tile::Void||TileAt(R,X,Y+1)==Tile::Void;
        const float RX=(B->Right-B->Left)*.5f,RY=(B->Bottom-B->Top)*.5f;
        const float NX=(X+.5f-(B->Left+B->Right)*.5f)/(RX*RX);
        const float NY=(Y+.5f-(B->Top+B->Bottom)*.5f)/(RY*RY);
        // The ellipse's outward normal must face the southeast camera.
        // An OR of X/Y halves incorrectly shortened its northern crown.
        return Exterior&&NX+NY>=0;
    }
    return (X==B->Right&&Y>=B->Top&&Y<=B->Bottom)||
           (Y==B->Bottom&&X>=B->Left&&X<=B->Right);
}

inline bool ShouldKeepFullHeightInteriorPost(const Room& R,int Area,
    const WorldInteriorCutawaySelection& Selected,int X,int Y) {
    if(!ShouldLowerWorldInteriorFace(R,Area,Selected,X,Y))return false;
    const auto* B=WorldInteriorAt(Selected.Index);
    if(B->Elliptical) {
        for(const auto& Support:WorldInteriorStructuralSupports)
            if(Support.Area==Area&&Support.X==X&&Support.Y==Y
                &&std::strcmp(Support.InteriorName,B->Name)==0)return true;
        return false;
    }
    if((X==B->Left||X==B->Right)&&(Y==B->Top||Y==B->Bottom))return true;
    if(X==B->Right)
        return TileAt(R,X,Y-1)!=Tile::Wall||TileAt(R,X,Y+1)!=Tile::Wall;
    return TileAt(R,X-1,Y)!=Tile::Wall||TileAt(R,X+1,Y)!=Tile::Wall;
}

// Retained compatibility for callers that lower a complete wall prism. New
// renderers use Face for the broad stone and Post only for a narrow support.
inline bool ShouldLowerWorldInteriorWall(const Room& R,int Area,
    const WorldInteriorCutawaySelection& Selected,int X,int Y) {
    return ShouldLowerWorldInteriorFace(R,Area,Selected,X,Y)&&
           !ShouldKeepFullHeightInteriorPost(R,Area,Selected,X,Y);
}
} // namespace Malediction
