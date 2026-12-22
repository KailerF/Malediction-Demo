#pragma once
#include "AppearanceModel.h"
#include "VisualTextureLayout.h"

namespace Malediction {
// Linear-source tone targets measured from approved01 cheek fur patches.
// Original black/grey/white head pixels are source families, not a second tone
// choice. A chosen Brown/Charcoal/Silver tone applies to every head shape.
struct AppearanceFurToneParameters {
    AppearanceColor Chroma; // Unit linear luminance; preserves painted shading.
    float Brightness;       // Relative to approved Brown reference luminance.
};
struct AppearanceFurRegion { float Left=0,Top=0,Right=0,Bottom=0; };
inline TextureRect AppearanceFurEyeSourceRect(int head,int view,int eyeIndex) {
    // Measured amber pixels on each actual template, not a global hue exemption.
    // Front has two eyes; each profile has one; the back has none.
    static constexpr TextureRect eyes[4][4][2]={
        {{{140,158,148,164},{182,158,190,164}},{{515,152,522,158},{}},{{},{}},{{1042,152,1051,159},{}}},
        {{{139,469,148,476},{183,469,191,476}},{{515,463,523,470},{}},{{},{}},{{1042,463,1050,470},{}}},
        {{{140,782,148,790},{183,783,191,789}},{{515,774,524,781},{}},{{},{}},{{1041,775,1049,782},{}}},
        {{{139,1072,148,1079},{183,1072,191,1079}},{{517,1067,523,1074},{}},{{},{}},{{1043,1068,1051,1075},{}}}
    };
    return head>=0&&head<4&&view>=0&&view<4&&eyeIndex>=0&&eyeIndex<2
        ?eyes[head][view][eyeIndex]:TextureRect{0,0,0,0};
}
inline AppearanceFurRegion AppearanceFurEyeRect(int head,int view,int eyeIndex) {
    const auto r=AppearanceFurEyeSourceRect(head,view,eyeIndex);
    return {r.Left/1254.f,r.Top/1254.f,r.Right/1254.f,r.Bottom/1254.f};
}
inline TextureRect AppearanceFurMouthSourceRect(int head,int view) {
    // Actual template source pixels; a tight mouth region protects low-chroma
    // ivory teeth only. It must not become a blanket white-fur exclusion.
    static constexpr TextureRect mouths[4][4]={
        {{146,209,177,225},{507,182,548,204},{0,0,0,0},{1013,182,1055,204}},
        {{147,519,179,537},{506,490,547,512},{0,0,0,0},{1013,492,1055,514}},
        {{147,832,179,850},{505,800,547,822},{0,0,0,0},{1013,803,1055,825}},
        {{148,1124,181,1142},{507,1094,548,1116},{0,0,0,0},{1014,1098,1056,1120}}
    };
    return head>=0&&head<4&&view>=0&&view<4?mouths[head][view]:TextureRect{0,0,0,0};
}
inline AppearanceFurRegion AppearanceFurMouthRect(int head,int view) {
    const auto r=AppearanceFurMouthSourceRect(head,view);
    return {r.Left/1254.f,r.Top/1254.f,r.Right/1254.f,r.Bottom/1254.f};
}
inline AppearanceFurToneParameters AppearanceFurTone(int tone) {
    static constexpr AppearanceFurToneParameters tones[]={
        {{1.74503596f,.81287898f,.65975497f},1.f},
        {{1.26010421f,.92977120f,.92977120f},.46829113f},
        {{1.22195501f,.94581759f,.88315270f},2.19828242f}
    };
    return tones[tone>=0&&tone<AppearanceToneCount?tone:0];
}
inline float AppearanceFurSourceLuminance(int sourceHeadVariant) {
    // Same anatomical rear-nape patch on the actual generated head atlas.
    static constexpr float sources[]={.0556547609f,.0434489677f,.194861421f,.431550863f};
    return sources[sourceHeadVariant>=0&&sourceHeadVariant<AppearanceHeadCount?sourceHeadVariant:0];
}
inline float AppearanceFurSourceFamilyGain(int sourceHeadVariant) {
    return AppearanceFurSourceLuminance(0)/AppearanceFurSourceLuminance(sourceHeadVariant);
}
inline AppearanceColor ApplyAppearanceFurTone(AppearanceColor source,int tone,
    int sourceHeadVariant,bool isHead,bool protectedPixel=false) {
    if(protectedPixel)return source;
    const auto selected=AppearanceFurTone(tone);
    const float sourceLuma=source.R*.2126f+source.G*.7152f+source.B*.0722f;
    const float value=sourceLuma*(isHead?AppearanceFurSourceFamilyGain(sourceHeadVariant):1.f)*selected.Brightness;
    return {value*selected.Chroma.R,value*selected.Chroma.G,value*selected.Chroma.B};
}
// The material must enable canonical fur explicitly even for tone0, and apply
// it only to measured/semantic fur. Preserve actual amber eyes, ivory lapels,
// red lining, weapons and metal. White source-colour calibration disables the
// mapping explicitly; it is not a playable appearance choice or a hidden tint.
}
