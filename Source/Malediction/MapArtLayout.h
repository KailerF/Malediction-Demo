#pragma once
#include <array>
#include <cstddef>

namespace Malediction
{
// A UHD painting has five off-map columns on each side of the 54x36 room.
// MapArtTileUV retains the unique full-field layout used by the survey map
// and the location-specific straw in the Cellblock. The five prop-free stone
// fields use MapFloorMaterialUV for a smaller, consistent paving scale.
inline constexpr int MapArtCanvasColumns = 64;
inline constexpr int MapArtCanvasRows = 36;
inline constexpr int MapArtRoomColumns = 54;
inline constexpr int MapArtRoomRows = 36;
inline constexpr int MapArtPaddingColumns = 5;
inline constexpr int MapArtPixelWidth = 3840;
inline constexpr int MapArtPixelHeight = 2160;
inline constexpr int MapArtTilePixels = 60;
inline constexpr std::array<const char*, 6> MapArtTextureNames = {{
    "map_cellblock_4k", "map_cold_passage_4k", "map_vigil_room_4k",
    "map_armory_4k", "map_riot_gallery_4k", "map_medical_chamber_4k"
}};

struct MapArtUV
{
    float U = 0;
    float V = 0;
    float Width = 0;
    float Height = 0;
    constexpr bool IsValid() const { return Width != 0 && Height != 0; }
};

constexpr bool IsMapArtRoomIndex(int room)
{
    return room >= 0 && room < static_cast<int>(MapArtTextureNames.size());
}
constexpr const char* MapArtTextureName(int room)
{
    return IsMapArtRoomIndex(room) ? MapArtTextureNames[static_cast<std::size_t>(room)] : nullptr;
}
constexpr bool IsMapArtTile(int x, int y)
{
    return x >= 0 && y >= 0 && x < MapArtRoomColumns && y < MapArtRoomRows;
}
constexpr MapArtUV MapArtTileUV(int x, int y)
{
    return IsMapArtTile(x, y)
        ? MapArtUV{static_cast<float>(x + MapArtPaddingColumns) / MapArtCanvasColumns,
                   static_cast<float>(y) / MapArtCanvasRows,
                   1.f / MapArtCanvasColumns, 1.f / MapArtCanvasRows}
        : MapArtUV{};
}

// Mirroring the complete playable field twice along each axis reduces the
// paving size without changing a source pixel or wrapping mismatched edges.
// Signed UV spans are intentional. The folds fall on whole cell boundaries.
constexpr MapArtUV MapFloorMaterialUV(int room, int x, int y)
{
    if (!IsMapArtRoomIndex(room) || !IsMapArtTile(x, y)) return MapArtUV{};
    if (room == 0) return MapArtTileUV(x, y);
    const bool MirrorX = x >= MapArtRoomColumns / 2;
    const bool MirrorY = y >= MapArtRoomRows / 2;
    return MapArtUV{
        static_cast<float>(MapArtPaddingColumns + (MirrorX ? 2 * (MapArtRoomColumns - x) : 2 * x)) / MapArtCanvasColumns,
        static_cast<float>(MirrorY ? 2 * (MapArtRoomRows - y) : 2 * y) / MapArtCanvasRows,
        (MirrorX ? -2.f : 2.f) / MapArtCanvasColumns,
        (MirrorY ? -2.f : 2.f) / MapArtCanvasRows
    };
}

static_assert(MapArtRoomColumns + 2 * MapArtPaddingColumns == MapArtCanvasColumns, "Room padding must match canvas width");
static_assert(MapArtRoomRows == MapArtCanvasRows, "Room rows must match canvas height");
static_assert(MapArtCanvasColumns * MapArtTilePixels == MapArtPixelWidth, "Map width must be pixel aligned");
static_assert(MapArtCanvasRows * MapArtTilePixels == MapArtPixelHeight, "Map height must be pixel aligned");
static_assert(MapArtTextureNames.size() == 6, "Exactly six district paintings are required");
static_assert(MapArtTextureName(-1) == nullptr && MapArtTextureName(6) == nullptr, "Invalid area indices must be rejected");
static_assert(MapArtTileUV(0, 0).U == 5.f / 64.f && MapArtTileUV(53, 35).U == 58.f / 64.f, "Horizontal UV layout must align with WorldModel");
static_assert(MapArtTileUV(53, 35).U + MapArtTileUV(53, 35).Width == 59.f / 64.f, "Last floor tile must end before padding");
static_assert(!MapArtTileUV(-1, 0).IsValid() && !MapArtTileUV(54, 0).IsValid() && !MapArtTileUV(0, 36).IsValid(), "Off-map tiles must be rejected");
}
