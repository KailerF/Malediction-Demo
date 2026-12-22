#pragma once
#include "AtlasLayout.h"
#include "WorldModel.h"

namespace Malediction {
// Actual source pixels in prison_tiles_atlas.png (1254 square). Wall interiors
// omit the coping moulding; it is drawn once as a separate, consistent top cap.
// Cell4's framed panel is never repeated across a whole facade: only its narrow
// stone post is used at structural ends. Cell6 is an authored chapel accent.
inline constexpr int WorldWallTexturePixels=1254;
inline constexpr AtlasPixelRect WorldPlainWallFace{320,400,624,624};
inline constexpr AtlasPixelRect WorldStoneWallCap{314,315,627,398};
inline constexpr AtlasPixelRect WorldStoneWallTop{314,315,627,377};
inline constexpr AtlasPixelRect WorldStructuralPost{7,350,43,620};
inline constexpr AtlasPixelRect WorldChapelNiche{628,315,940,626};

struct WorldWallAppearance {
    AtlasPixelRect Face=WorldPlainWallFace;
    AtlasPixelRect Cap=WorldStoneWallCap;
    AtlasPixelRect Post=WorldStructuralPost;
    bool Visible=false;
    bool PostLeft=false;
    bool PostRight=false;
    bool Niche=false;
    bool Flip=false;
    // Fractions of the complete elevation's destination height/width. Keep its
    // existing bottom anchored to the collision wall; never shift floor routes.
    float CapHeightFraction=.19f;
    float PostWidthFraction=.12f;
    AtlasUV FaceUV() const { return NormalizedAtlasUV(Face,WorldWallTexturePixels,WorldWallTexturePixels); }
    AtlasUV CapUV() const { return NormalizedAtlasUV(Cap,WorldWallTexturePixels,WorldWallTexturePixels); }
    AtlasUV PostUV() const { return NormalizedAtlasUV(Post,WorldWallTexturePixels,WorldWallTexturePixels); }
};

inline bool WorldFrontWall(const Room& R,int X,int Y) {
    return X>=0 && Y>=0 && X<R.Width && Y<R.Height
        && TileAt(R,X,Y)==Tile::Wall && TileAt(R,X,Y+1)!=Tile::Wall
        && TileAt(R,X,Y+1)!=Tile::Bars;
}

inline bool WorldAuthoredWallNiche(int Area,int X,int Y,int Span) {
    // Vigil's upper chapel altar and Medical's upper mortuary alcove. These are
    // spatial landmarks, never a modulo/random decorative wall selection.
    const int Center=Area==2 && Y==4?37:Area==5 && Y==4?40:-1;
    return Center>=X && Center<X+Span;
}

inline WorldWallAppearance SampleWorldWallPresentation(const Room& R,int Area,int X,int Y,int Span=1) {
    WorldWallAppearance A;
    if(Span<1 || Span>2 || !WorldFrontWall(R,X,Y) || X+Span>R.Width) return A;
    for(int I=1;I<Span;++I) if(!WorldFrontWall(R,X+I,Y)) return A;
    A.Visible=true;
    // Alternating mirrored samples meet identical texels at shared span ends,
    // avoiding the abrupt left/right colour jump of repeated full atlas cells.
    A.Flip=((X/2+Area+Y)&1)!=0;
    A.PostLeft=!WorldFrontWall(R,X-1,Y);
    A.PostRight=!WorldFrontWall(R,X+Span,Y);
    A.Niche=WorldAuthoredWallNiche(Area,X,Y,Span);
    if(A.Niche) { A.Face=WorldChapelNiche; A.CapHeightFraction=0.f; }
    return A;
}

inline AtlasUV WorldWallTopUV() {
    return NormalizedAtlasUV(WorldStoneWallTop,WorldWallTexturePixels,WorldWallTexturePixels);
}
} // namespace Malediction
