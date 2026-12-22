#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Malediction {
// Encounter-local, stage-space marks. The renderer archives a completed turn
// once; later animation queues can be replaced without losing its ground.
struct CombatGroundStain {
    float X=0,Y=0,Radius=0,Shade=0,Rotation=0;
};
class CombatBloodHistory {
public:
    static constexpr std::size_t Capacity=96;
    CombatBloodHistory() { Ground.reserve(Capacity); }
    void Reset() { Ground.clear();ArchivedThrough=0; }
    bool IsArchived(int Round) const { return Round>0&&Round<=ArchivedThrough; }
    // Combat rounds are strictly increasing within one encounter. Keeping a
    // high-water mark bounds duplicate bookkeeping as well as stain storage.
    bool BeginArchive(int Round) {
        if(Round<=0||Round<=ArchivedThrough)return false;
        ArchivedThrough=Round;return true;
    }
    bool Add(const CombatGroundStain& Stain) {
        if(!std::isfinite(Stain.X)||!std::isfinite(Stain.Y)||!std::isfinite(Stain.Radius)
            ||!std::isfinite(Stain.Shade)||!std::isfinite(Stain.Rotation)
            ||Stain.Radius<=0||Stain.Shade<0||Stain.Shade>1)return false;
        if(Ground.size()==Capacity)Ground.erase(Ground.begin());
        Ground.push_back(Stain);return true;
    }
    const std::vector<CombatGroundStain>& Stains() const { return Ground; }
private:
    std::vector<CombatGroundStain> Ground;
    int ArchivedThrough=0;
};
// Deterministic particles: identical at any frame rate, and no per-frame random
// flicker. Coordinates are relative to the wound; positive Y is down.
struct BloodDrop {
    float X=0,Y=0,TrailX=0,TrailY=0,Radius=0,Alpha=0,FloorX=0,FloorY=0;
    float LandingTime=0,StainRadius=0;
    bool Landed=false;
};
inline float BloodNoise(std::uint32_t Seed,int Index,int Lane) {
    std::uint32_t X=Seed+static_cast<std::uint32_t>(Index)*0x9e3779b9u+static_cast<std::uint32_t>(Lane)*0x85ebca6bu;
    X^=X>>16;X*=0x7feb352du;X^=X>>15;X*=0x846ca68bu;X^=X>>16;
    return static_cast<float>(X&0xffffffu)/16777215.f;
}
inline BloodDrop SampleBloodDrop(std::uint32_t Seed,int Index,float Age,float Direction,float GroundDistance,float Strength) {
    BloodDrop D;
    const float N0=BloodNoise(Seed,Index,0),N1=BloodNoise(Seed,Index,1),N2=BloodNoise(Seed,Index,2);
    const float Delay=Index<12?0.f:N2*.065f;
    const float T=std::max(0.f,Age-Delay),Gravity=620.f;
    const float VX=Direction*(45.f+N0*235.f)*(0.70f+Strength*.30f);
    const float VY=-(30.f+N1*195.f);
    D.LandingTime=(-VY+std::sqrt(VY*VY+2.f*Gravity*GroundDistance))/Gravity;
    const float SampleT=std::min(T,D.LandingTime),TrailT=std::max(0.f,SampleT-.018f-N2*.012f);
    D.X=VX*SampleT;D.Y=VY*SampleT+.5f*Gravity*SampleT*SampleT;
    D.TrailX=VX*TrailT;D.TrailY=VY*TrailT+.5f*Gravity*TrailT*TrailT;
    D.Radius=(Index<10?1.8f:0.65f)+(N2*(Index<10?2.0f:1.2f));
    D.Alpha=Age<Delay?0.f:std::clamp(T*32.f,0.f,1.f)*(1.f-std::clamp((T-D.LandingTime)*.4f,0.f,.25f));
    D.FloorX=VX*D.LandingTime;D.FloorY=GroundDistance+(N1-.5f)*15.f;
    D.Landed=T>=D.LandingTime;D.StainRadius=D.Radius*(1.5f+N0);
    return D;
}
inline int BloodParticleCount(int Damage,bool Guarded) {return Guarded?12:std::clamp(22+Damage,24,56);}
}
