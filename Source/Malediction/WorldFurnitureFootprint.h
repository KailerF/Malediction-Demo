#pragma once
#include "WorldProjection.h"
#include <array>
#include <cmath>
#include <algorithm>

namespace Malediction {
struct FurnitureFloorBounds {float HalfX,HalfY;};
struct BedPresentation {
    float Height,SourceHeight,PivotX,PivotY;
    std::array<WorldProjectionPoint,4> Feet;
};
// Original texture floor contacts, not the mattress/sprite rectangle. The
// infirmary bed runs along world X; the straw cot along world Y. Both are
// converted through the same fixed 2:1 ground projection as their drawing.
inline constexpr BedPresentation PaintedBed(bool infirmary) {
    return infirmary?
        BedPresentation{86,531,322,448,{{{70,374},{263,300},{575,520},{377,585}}}}:
        BedPresentation{80,289,462,204.5f,{{{338,248},{434,297},{585,157},{493,112}}}};
}
inline FurnitureFloorBounds BedFloorBounds(bool infirmary) {
    const auto bed=PaintedBed(infirmary);
    FurnitureFloorBounds result{0,0};
    for(const auto& foot:bed.Feet) {
        const auto point=ScreenMovementToWorld((foot.X-bed.PivotX)*bed.Height/bed.SourceHeight,
                                               (foot.Y-bed.PivotY)*bed.Height/bed.SourceHeight);
        result.HalfX=std::max(result.HalfX,std::abs(point.X));
        result.HalfY=std::max(result.HalfY,std::abs(point.Y));
    }
    return result;
}
} // namespace Malediction
