#pragma once
#include "AtlasLayout.h"
#include "WorldModel.h"
#include "VisualTextureLayout.h"
#include <cstring>

namespace Malediction {
struct GroundDressing {
    int Area, Cell, X, Y, Width, Height;
    float Opacity;
    bool AfterRiot=false;
    const char* TextureName=nullptr;
};
// Each painting follows a real room surface. Decals share one
// measured registration between the scene and survey and never paint masonry.
inline constexpr GroundDressing WorldGroundDressing[] = {
    {0,0,9,11,2,4,.74f,true}, {0,0,18,10,5,3,.72f,true},
    {0,0,35,16,4,2,.90f,true}, {0,1,26,18,6,3,.90f,true},
    {0,3,9,8,2,3,.66f},
    {0,3,36,10,3,4,.64f}, {0,3,45,10,3,4,.64f},
    {0,3,9,25,3,4,.64f}, {0,3,22,25,3,4,.62f},
    {0,3,35,25,3,4,.62f}, {0,3,46,25,3,4,.64f},
    {0,2,18,10,4,4,.72f,false,"world_floor_details_atlas"},
    {1,0,13,15,5,4,.90f}, {1,1,34,25,5,3,.84f},
    {1,3,7,28,3,3,.60f},
    {1,1,24,26,3,3,.88f,false,"world_floor_details_atlas"},
    {1,1,12,27,3,3,.85f,false,"world_floor_details_atlas"},
    {1,1,41,28,3,3,.85f,false,"world_floor_details_atlas"},
    // The crypt's single painted prop is the sole Vigil binding seal. No
    // additional ground circle belongs in the ordinary memorial nave/chancel.
    {2,0,8,28,5,3,.58f},
    {2,0,21,16,12,6,.88f,false,"world_floor_details_atlas"},
    {3,0,13,20,3,4,.80f}, {3,1,36,21,5,3,.84f},
    {3,2,7,6,4,4,.78f,false,"world_floor_details_atlas"},
    {3,2,31,6,4,4,.78f,false,"world_floor_details_atlas"},
    {3,2,33,27,4,4,.82f,false,"world_floor_details_atlas"},
    {4,0,12,16,8,5,.95f}, {4,1,25,20,6,4,.95f},
    {4,0,41,19,4,3,.90f},
    {4,2,8,7,4,4,.74f,false,"world_floor_details_atlas"},
    {5,2,19,10,16,18,.64f}, {5,0,23,15,8,7,.90f},
    {5,1,35,16,6,5,.90f},
    {5,3,12,6,5,5,.88f,false,"world_floor_details_atlas"},
    {5,3,36,6,5,5,.88f,false,"world_floor_details_atlas"}
};
inline const char* WorldGroundDressingTexture(const GroundDressing& D) {
    return D.TextureName?D.TextureName:"world_ground_dressing_atlas";
}
inline bool WorldGroundDressingSource(const GroundDressing& D,AtlasPixelRect& Source) {
    if(D.Cell<0||D.Cell>=4)return false;
    if(std::strcmp(WorldGroundDressingTexture(D),"world_floor_details_atlas")==0) {
        // Exact measured non-overlapping crops. The rug crosses a nominal
        // quadrant boundary; .5 quadrant UVs would cut it and sample foreign art.
        const auto& Crop=WorldFloorDetailsTextureRects[D.Cell];
        Source={Crop.Left,Crop.Top,Crop.Right,Crop.Bottom};return true;
    }
    if(std::strcmp(WorldGroundDressingTexture(D),"world_ground_dressing_atlas")!=0)return false;
    Source={(D.Cell%2)*627,(D.Cell/2)*627,(D.Cell%2+1)*627,(D.Cell/2+1)*627};return true;
}
inline bool WorldGroundTileUV(const GroundDressing& D,int Area,int X,int Y,bool Riot,AtlasUV& UV) {
    if(D.Area<0||D.Area>=6||D.Area!=Area||D.Width<=0||D.Height<=0||(D.AfterRiot&&!Riot)
        ||X<D.X||Y<D.Y||X>=D.X+D.Width||Y>=D.Y+D.Height)return false;
    AtlasPixelRect Source;if(!WorldGroundDressingSource(D,Source))return false;
    const float W=static_cast<float>(Source.Width()),H=static_cast<float>(Source.Height());
    UV={(Source.Left+(X-D.X)*W/D.Width)/1254.f,
        (Source.Top+(Y-D.Y)*H/D.Height)/1254.f,W/D.Width/1254.f,H/D.Height/1254.f};
    return true;
}
inline bool WorldGroundTileUV(const Room& R,const GroundDressing& D,int Area,int X,int Y,bool Riot,AtlasUV& UV) {
    return TileSupportsWalking(TileAt(R,X,Y))&&WorldGroundTileUV(D,Area,X,Y,Riot,UV);
}
} // namespace Malediction
