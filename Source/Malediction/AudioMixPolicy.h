#pragma once
// Measurable per-cue mix policy. Real-time envelopes do not change saved sliders,
// gameplay clocks, narration timing, or source PCM. No Unreal dependency.
#include <algorithm>
#include <array>
#include <cmath>

namespace Malediction {
enum class FoleyCue { General, StoneThrow, StoneImpact, WallCollapse };
struct FoleyMixProfile {
    float BaseGain=.55f,VoiceFloor=0,TailVoiceFloor=0;
    double VoiceHold=0,VoiceRelease=0;
    float MusicFloor=1;
    double Attack=.018,Hold=0,Release=0;
};
inline FoleyMixProfile FoleyProfile(FoleyCue cue) {
    switch(cue) {
    case FoleyCue::StoneThrow:return {1.55f,.86f,.86f,0,0,.46f,.018,.22,.28};
    case FoleyCue::StoneImpact:return {1.90f,.90f,.90f,0,0,.42f,.014,.24,.30};
    // Keep the music below all falling/settling stones, then release after the
    // actual1.85s cue. The original return at1.45s masked the audible finish.
    case FoleyCue::WallCollapse:return {1.60f,.95f,.85f,.95,.45,.24f,.018,1.85,.32};
    default:return {};
    }
}
inline double AudioSmooth(double value) {value=std::clamp(value,0.0,1.0);return value*value*(3-2*value);}
struct FoleyPlayback {
    FoleyCue Cue=FoleyCue::General;
    double Started=0,Duration=0;
    bool Protected(double now) const {return Cue!=FoleyCue::General&&std::isfinite(now)&&now>=Started&&now<Started+Duration;}
    float MinimumVoiceGain(double now) const {
        if(Cue==FoleyCue::General||!std::isfinite(now))return 0;
        const auto profile=FoleyProfile(Cue);
        if(profile.VoiceRelease<=0)return profile.VoiceFloor;
        const double progress=AudioSmooth((now-Started-profile.VoiceHold)/profile.VoiceRelease);
        return static_cast<float>(profile.VoiceFloor+(profile.TailVoiceFloor-profile.VoiceFloor)*progress);
    }
};
class FoleyMusicEnvelope {
    struct Pulse {FoleyMixProfile Profile;double Started=-1e12;};
    std::array<Pulse,6> Pulses{};
    unsigned Next=0;
public:
    void Reset() {*this={};}
    void Trigger(FoleyCue cue,double now) {
        if(cue==FoleyCue::General||!std::isfinite(now))return;
        Pulses[Next]={FoleyProfile(cue),now};Next=(Next+1)%static_cast<unsigned>(Pulses.size());
    }
    float Sample(double now) const {
        if(!std::isfinite(now))return 1;
        double gain=1;
        for(const auto& pulse:Pulses) {
            const auto& p=pulse.Profile;const double age=now-pulse.Started;
            if(age<0||age>=p.Attack+p.Hold+p.Release)continue;
            double depth=age<p.Attack?AudioSmooth(age/p.Attack):
                age<p.Attack+p.Hold?1:1-AudioSmooth((age-p.Attack-p.Hold)/p.Release);
            gain=std::min(gain,1-(1-p.MusicFloor)*depth);
        }
        // Overlaps use the strongest active duck, never repeated gain products.
        return static_cast<float>(std::clamp(gain,.24,1.0));
    }
};
} // namespace Malediction
