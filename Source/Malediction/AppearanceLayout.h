// Generated metadata only: source PNG pixels are unchanged.
#pragma once
#include "VisualTextureLayout.h"
#include <cstring>
struct AppearanceHeadFrame { TextureRect Ink; float NeckX; float NeckY; float ReferenceHeight; };
inline constexpr int AppearanceAtlasWidth=1254;
inline constexpr int AppearanceAtlasHeight=1254;
inline constexpr AppearanceHeadFrame VampireAppearanceHeadFrames[16] = {
    {{86, 97, 242, 271}, 164.000f, 258.800f, 137.700f},
    {{400, 97, 560, 272}, 464.400f, 254.610f, 133.380f},
    {{703, 98, 851, 269}, 777.000f, 253.640f, 131.930f},
    {{1009, 100, 1168, 272}, 1104.000f, 254.880f, 131.040f},
    {{94, 394, 234, 575}, 164.000f, 562.380f, 145.140f},
    {{403, 397, 553, 576}, 463.400f, 558.250f, 138.250f},
    {{716, 398, 847, 575}, 781.500f, 559.160f, 138.400f},
    {{1018, 397, 1164, 576}, 1105.200f, 558.250f, 138.250f},
    {{76, 708, 243, 895}, 159.500f, 865.550f, 131.760f},
    {{383, 709, 558, 898}, 453.400f, 866.400f, 131.350f},
    {{701, 708, 870, 898}, 785.500f, 856.940f, 122.760f},
    {{1010, 708, 1184, 896}, 1114.000f, 864.560f, 130.640f},
    {{96, 1004, 229, 1176}, 162.500f, 1163.920f, 154.560f},
    {{412, 1006, 543, 1176}, 464.800f, 1159.060f, 147.740f},
    {{714, 1005, 847, 1173}, 780.500f, 1157.880f, 147.600f},
    {{1026, 1008, 1157, 1175}, 1104.200f, 1158.330f, 145.070f},
};
inline constexpr AppearanceHeadFrame WerewolfAppearanceHeadFrames[16] = {
    {{84, 76, 241, 260}, 162.500f, 223.800f, 113.400f},
    {{381, 77, 569, 259}, 449.240f, 223.180f, 110.360f},
    {{704, 76, 859, 260}, 781.500f, 223.800f, 113.400f},
    {{996, 75, 1178, 258}, 1111.920f, 221.990f, 110.980f},
    {{83, 386, 245, 573}, 164.000f, 536.230f, 115.290f},
    {{380, 385, 568, 571}, 448.240f, 534.420f, 112.840f},
    {{704, 387, 861, 571}, 782.500f, 534.800f, 113.400f},
    {{996, 385, 1182, 571}, 1114.480f, 534.420f, 112.840f},
    {{83, 699, 244, 884}, 163.500f, 847.610f, 114.030f},
    {{379, 695, 569, 884}, 447.960f, 846.850f, 114.700f},
    {{704, 699, 861, 884}, 782.500f, 847.610f, 114.030f},
    {{996, 696, 1181, 884}, 1113.840f, 847.040f, 114.080f},
    {{84, 991, 246, 1177}, 165.000f, 1140.420f, 114.660f},
    {{381, 989, 569, 1176}, 449.240f, 1139.230f, 113.460f},
    {{705, 992, 860, 1177}, 782.500f, 1140.610f, 114.030f},
    {{997, 991, 1181, 1176}, 1114.200f, 1139.610f, 112.220f},
};
inline constexpr AppearanceHeadFrame NecromancerAppearanceHeadFrames[16] = {
    {{77, 93, 246, 270}, 161.500f, 243.780f, 128.020f},
    {{384, 93, 538, 268}, 446.000f, 240.350f, 124.830f},
    {{702, 92, 866, 269}, 784.000f, 227.210f, 112.450f},
    {{1030, 93, 1186, 269}, 1123.200f, 241.200f, 125.560f},
    {{72, 380, 246, 561}, 159.000f, 530.680f, 116.820f},
    {{391, 380, 547, 562}, 453.800f, 531.520f, 117.480f},
    {{698, 380, 871, 562}, 784.500f, 527.960f, 113.920f},
    {{1021, 380, 1179, 562}, 1115.400f, 531.520f, 117.480f},
    {{99, 674, 218, 867}, 158.500f, 838.540f, 111.510f},
    {{398, 677, 541, 865}, 455.600f, 833.560f, 106.720f},
    {{727, 675, 841, 860}, 784.000f, 823.610f, 101.360f},
    {{1024, 677, 1164, 866}, 1107.600f, 834.400f, 107.300f},
    {{74, 966, 243, 1145}, 158.500f, 1115.000f, 115.500f},
    {{388, 969, 545, 1147}, 451.200f, 1117.160f, 114.840f},
    {{701, 966, 866, 1149}, 783.500f, 1114.780f, 114.560f},
    {{1021, 966, 1181, 1148}, 1116.600f, 1117.520f, 117.480f},
};
inline const AppearanceHeadFrame* FindAppearanceHeadFrame(const char* AtlasName,int Variant,int View) {
    if(!AtlasName || Variant<0 || Variant>=4 || View<0 || View>=4) return nullptr;
    const int Index=Variant*4+View;
    if(std::strcmp(AtlasName,"vampire_heads_atlas") == 0) return &VampireAppearanceHeadFrames[Index];
    if(std::strcmp(AtlasName,"werewolf_heads_atlas") == 0) return &WerewolfAppearanceHeadFrames[Index];
    if(std::strcmp(AtlasName,"necromancer_heads_atlas") == 0) return &NecromancerAppearanceHeadFrames[Index];
    return nullptr;
}
inline const TextureRect* FindAppearanceHeadRect(const char* AtlasName,int Variant,int View) {
    const auto* Frame=FindAppearanceHeadFrame(AtlasName,Variant,View); return Frame?&Frame->Ink:nullptr;
}
