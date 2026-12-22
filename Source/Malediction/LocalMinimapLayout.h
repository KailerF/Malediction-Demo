#pragma once
#include "WorldModel.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace Malediction {
// HUD coordinates scale uniformly with the existing 1280x720 canvas. The
// aperture is north-up, follows the player's real ground position and covers
// thirteen world tiles rather than shrinking an entire district into a stamp.
inline constexpr float LocalMapCentreX=1164.f,LocalMapCentreY=194.f;
inline constexpr float LocalMapRadius=82.f,LocalMapWorldRadius=6.5f;
inline constexpr float LocalMapPixelsPerTile=LocalMapRadius/LocalMapWorldRadius;
inline constexpr int LocalMapClipSides=64;
struct LocalMapPoint {float X=0,Y=0;};
struct LocalMapVertex {float X=0,Y=0,U=0,V=0;};
inline LocalMapPoint LocalMapPosition(float X,float Y,float PlayerX,float PlayerY) {
    return {(X-PlayerX)*LocalMapPixelsPerTile,(Y-PlayerY)*LocalMapPixelsPerTile};
}
inline constexpr float LocalMapFacingDegrees(int Facing) {
    return Facing==0?90.f:Facing==1?0.f:Facing==2?-90.f:180.f;
}
// Clip textured rectangles geometrically. UVs are interpolated at every
// intersection: edge tiles and icons never bleed outside the circular lens.
inline std::vector<LocalMapVertex> ClipLocalMapRect(float X,float Y,float W,float H,
    float U,float V,float UW,float VH) {
    if(W<=0||H<=0)return {};
    const float NX=std::clamp(0.f,X,X+W),NY=std::clamp(0.f,Y,Y+H);
    if(NX*NX+NY*NY>LocalMapRadius*LocalMapRadius)return {};
    std::vector<LocalMapVertex> Polygon={{X,Y,U,V},{X+W,Y,U+UW,V},
        {X+W,Y+H,U+UW,V+VH},{X,Y+H,U,V+VH}};
    const float LocalPi=3.14159265358979323846f;
    const float Apothem=LocalMapRadius*std::cos(LocalPi/LocalMapClipSides);
    bool Interior=true;
    for(const auto& P:Polygon)if(P.X*P.X+P.Y*P.Y>Apothem*Apothem)Interior=false;
    if(Interior)return Polygon;
    for(int Edge=0;Edge<LocalMapClipSides&&!Polygon.empty();++Edge) {
        const float A=(Edge+.5f)*2*LocalPi/LocalMapClipSides;
        const float EX=std::cos(A),EY=std::sin(A);
        std::vector<LocalMapVertex> Result;Result.reserve(Polygon.size()+1);
        LocalMapVertex Previous=Polygon.back();
        float PreviousDistance=Apothem-Previous.X*EX-Previous.Y*EY;
        for(const auto& Current:Polygon) {
            const float Distance=Apothem-Current.X*EX-Current.Y*EY;
            if((Distance>=0)!=(PreviousDistance>=0)) {
                const float T=PreviousDistance/(PreviousDistance-Distance);
                Result.push_back({Previous.X+(Current.X-Previous.X)*T,
                    Previous.Y+(Current.Y-Previous.Y)*T,
                    Previous.U+(Current.U-Previous.U)*T,
                    Previous.V+(Current.V-Previous.V)*T});
            }
            if(Distance>=0)Result.push_back(Current);
            Previous=Current;PreviousDistance=Distance;
        }
        Polygon=std::move(Result);
    }
    return Polygon;
}
// The opening's auxiliary bars are a dynamic presentation/collision override,
// so the survey must check them as well as ordinary walls and the keyed gate.
inline bool LocalMapActorVisible(const Room& Map,int Area,bool Riot,bool CellOpen,
    float PlayerX,float PlayerY,float ActorX,float ActorY) {
    const auto P=LocalMapPosition(ActorX,ActorY,PlayerX,PlayerY);
    if(P.X*P.X+P.Y*P.Y>(LocalMapRadius-4)*(LocalMapRadius-4))return false;
    if(!HasInteractionLine(Map,PlayerX,PlayerY,ActorX,ActorY,CellOpen))return false;
    if(Area!=0||Riot)return true;
    const float DX=ActorX-PlayerX,DY=ActorY-PlayerY;
    const int Steps=std::max(1,static_cast<int>(std::ceil(std::sqrt(DX*DX+DY*DY)/.12f)));
    for(int I=0;I<=Steps;++I) {
        const float T=static_cast<float>(I)/Steps;
        if(IsOpeningCellDoorway(static_cast<int>(std::floor(PlayerX+DX*T)),
            static_cast<int>(std::floor(PlayerY+DY*T))))return false;
    }
    return true;
}
}
