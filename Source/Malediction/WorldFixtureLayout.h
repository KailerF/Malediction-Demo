#pragma once
#include "WorldModel.h"
#include "AtlasLayout.h"
#include <array>

namespace Malediction {
enum class WallFixtureFace { South, East };
struct WallFixture {
    int Area, X, Y;
    WallFixtureFace Face;
};
// Fixed working stations and occupied wards. These are real masonry mounts,
// not randomly distributed floor objects or painted doors on a wall texture.
inline constexpr std::array<WallFixture,37> WallFixtures{{
    {0,9,7,WallFixtureFace::South},
    {0,19,4,WallFixtureFace::South},{0,27,4,WallFixtureFace::South},
    {0,37,9,WallFixtureFace::South},{0,46,9,WallFixtureFace::South},
    {0,8,27,WallFixtureFace::East},{0,21,27,WallFixtureFace::East},
    {0,34,27,WallFixtureFace::East},{0,45,27,WallFixtureFace::East},
    {1,8,4,WallFixtureFace::South},{1,21,4,WallFixtureFace::South},
    {1,30,4,WallFixtureFace::South},{1,46,4,WallFixtureFace::South},
    {1,5,28,WallFixtureFace::East},{1,29,30,WallFixtureFace::East},
    {2,8,4,WallFixtureFace::South},{2,20,4,WallFixtureFace::South},
    {2,31,4,WallFixtureFace::South},{2,45,4,WallFixtureFace::South},
    {2,5,28,WallFixtureFace::East},{2,29,28,WallFixtureFace::East},
    {3,8,4,WallFixtureFace::South},{3,21,4,WallFixtureFace::South},
    {3,31,4,WallFixtureFace::South},{3,46,4,WallFixtureFace::South},
    {3,5,28,WallFixtureFace::East},{3,29,28,WallFixtureFace::East},
    {4,8,4,WallFixtureFace::South},{4,20,4,WallFixtureFace::South},
    {4,34,4,WallFixtureFace::South},{4,46,4,WallFixtureFace::South},
    {4,5,28,WallFixtureFace::East},{4,30,28,WallFixtureFace::East},
    {5,8,4,WallFixtureFace::South},{5,17,4,WallFixtureFace::South},
    {5,36,4,WallFixtureFace::South},{5,46,4,WallFixtureFace::South}
}};
inline constexpr int WallSconceWidth=1536,WallSconceHeight=1024;
struct WallSconceView {
    AtlasPixelRect Ink;
    float MountX,MountY,FlameX,FlameY;
};
// Independently painted perpendicular views. The anchor is on the backplate,
// not the bowl; positive UV extents preserve the wax and iron asymmetry.
inline constexpr WallSconceView SconceView(WallFixtureFace face) {
    return face==WallFixtureFace::South?
        WallSconceView{{185,84,740,928},270,536,551,150}:
        WallSconceView{{797,113,1353,957},1277,536,993,185};
}
inline bool WallFixtureHasMasonry(const Room& room,const WallFixture& fixture) {
    if(TileAt(room,fixture.X,fixture.Y)!=Tile::Wall)return false;
    const int x=fixture.X+(fixture.Face==WallFixtureFace::East?1:0);
    const int y=fixture.Y+(fixture.Face==WallFixtureFace::South?1:0);
    const Tile adjacent=TileAt(room,x,y);
    return TileSupportsWalking(adjacent) && IsWalkable(room,x,y);
}
} // namespace Malediction
