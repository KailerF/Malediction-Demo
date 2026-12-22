#pragma once

namespace Malediction {

// Logical-world coordinates remain unchanged. Only their presentation uses this
// fixed 2:1 ground plane, measured in the HUD's 1280 by 720 logical viewport.
inline constexpr float WorldProjectionOriginX = 640.f;
inline constexpr float WorldProjectionOriginY = 342.f;
inline constexpr float WorldProjectionHalfTileWidth = 48.f;
inline constexpr float WorldProjectionHalfTileHeight = 24.f;

struct WorldProjectionPoint {
    float X = 0.f;
    float Y = 0.f;
};

struct WorldTileQuad {
    // Logical NW, NE, SE, SW become screen top, right, bottom, left.
    WorldProjectionPoint NW;
    WorldProjectionPoint NE;
    WorldProjectionPoint SE;
    WorldProjectionPoint SW;
};

inline constexpr WorldProjectionPoint ProjectWorldPoint(
    float X, float Y, float CameraX = 0.f, float CameraY = 0.f) {
    return {
        WorldProjectionOriginX + ((X - CameraX) - (Y - CameraY)) * WorldProjectionHalfTileWidth,
        WorldProjectionOriginY + ((X - CameraX) + (Y - CameraY)) * WorldProjectionHalfTileHeight
    };
}

// Inverse on the ground plane. Elevated wall/sprite pixels must first be
// resolved to their ground contact; their visual height is not a world offset.
inline constexpr WorldProjectionPoint ScreenToWorld(
    float ScreenX, float ScreenY, float CameraX = 0.f, float CameraY = 0.f) {
    const float Difference = (ScreenX - WorldProjectionOriginX) / WorldProjectionHalfTileWidth;
    const float Sum = (ScreenY - WorldProjectionOriginY) / WorldProjectionHalfTileHeight;
    return {CameraX + (Sum + Difference) * .5f, CameraY + (Sum - Difference) * .5f};
}

// Apply the ground-plane inverse to a direction, without an origin/camera.
// Input deadzones belong to the original digital/stick vector before this
// scale conversion; the caller then normalizes logical-world travel speed.
inline constexpr WorldProjectionPoint ScreenMovementToWorld(float ScreenX, float ScreenY) {
    const float Difference = ScreenX / WorldProjectionHalfTileWidth;
    const float Sum = ScreenY / WorldProjectionHalfTileHeight;
    return {(Sum + Difference) * .5f, (Sum - Difference) * .5f};
}

inline constexpr WorldTileQuad WorldTileCorners(
    float TileX, float TileY, float CameraX = 0.f, float CameraY = 0.f) {
    return {
        ProjectWorldPoint(TileX, TileY, CameraX, CameraY),
        ProjectWorldPoint(TileX + 1.f, TileY, CameraX, CameraY),
        ProjectWorldPoint(TileX + 1.f, TileY + 1.f, CameraX, CameraY),
        ProjectWorldPoint(TileX, TileY + 1.f, CameraX, CameraY)
    };
}

// Sort ground contacts from low to high depth. Camera translation changes all
// projected Y values equally, so it must not reorder entities. Equal depths
// require the renderer's stable tie-breaker; sprite top/height never enters it.
inline constexpr float WorldGroundDepth(float X, float Y) {
    return X + Y;
}

} // namespace Malediction
