#pragma once
// Presentation only: model damage and its one-action contract stay at impact.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Malediction {
struct ConcurrentDodgeSample {
    bool Active=false,Clear=false,Recovering=false;
    float Progress=0;
};
struct ConcurrentDodgeTimeline {
    std::uint64_t Token=0,PresentedToken=0;
    double Started=0,ClearAt=0,ImpactAt=0,PassAt=0,FinishedAt=0;
    float ClearBegin=0,ClearEnd=0;
    void Reset(){*this={};}
    bool Start(std::uint64_t token,double now,double impactRemaining,double tailSeconds,
               float duration,float clearBegin,float clearEnd,bool ready) {
        if(!ready||!token||Token==token||!std::isfinite(now)||!std::isfinite(impactRemaining)
            ||!std::isfinite(tailSeconds)||!std::isfinite(duration)||!std::isfinite(clearBegin)
            ||!std::isfinite(clearEnd)||impactRemaining<=0||tailSeconds<0||duration<=0
            ||clearBegin<=0||clearBegin>=clearEnd||clearEnd>=1)return false;
        Token=token;PresentedToken=0;Started=now;ClearBegin=clearBegin;ClearEnd=clearEnd;
        // Impact is FIRST physical contact, not a center inside the victim.
        // Even a .94 input reaches a whole clear drawing before that contact.
        ClearAt=now+std::min(static_cast<double>(duration*clearBegin),
                           impactRemaining-std::min(.025,impactRemaining*.5));
        ImpactAt=now+impactRemaining;PassAt=ImpactAt+tailSeconds;
        FinishedAt=PassAt+duration*(1.0-clearEnd);
        return true;
    }
    ConcurrentDodgeSample Sample(double now)const {
        if(!Token||!std::isfinite(now)||now<Started||now>=FinishedAt)return {};
        ConcurrentDodgeSample out;out.Active=true;
        if(now<ClearAt)out.Progress=static_cast<float>(ClearBegin*(now-Started)/(ClearAt-Started));
        else if(now<PassAt){out.Clear=true;out.Progress=static_cast<float>(ClearBegin+(ClearEnd-ClearBegin)*(now-ClearAt)/(PassAt-ClearAt));}
        else {out.Recovering=true;out.Progress=static_cast<float>(ClearEnd+(1-ClearEnd)*(now-PassAt)/(FinishedAt-PassAt));}
        return out;
    }
    void MarkDrawn(std::uint64_t token){if(token==Token)PresentedToken=token;}
    bool SuppressQueuedDodge(std::uint64_t token)const{return token&&token==PresentedToken;}
    double RecoveryRemaining(double now)const{return Token?std::max(0.0,FinishedAt-now):0.0;}
};
struct DodgeProjectilePoint {float X=0,Y=0;};
struct DodgeProjectileFlight {
    bool Measured=false;
    float FromX=0,FromY=0,ContactX=0,ContactY=0; // Contact is the standing painted head's front surface.
    float WoundX=0,WoundY=0; // Occupied head pixel; centerline remains ContactY.
    float RadiusX=15,RadiusY=12.12f,FlightSeconds=1;
    float CenterAtContactX()const{return ContactX+RadiusX;}
    float Speed()const{return (FromX-CenterAtContactX())/FlightSeconds;}
    // A directed shallow lob settles to a horizontal tangent at first contact.
    // It uses the SAME fixed curve for hit and dodge. The surviving projectile
    // carries on along that tangent; input cannot redirect it away from a body.
    DodgeProjectilePoint Sample(float progress)const {
        const float p=std::max(0.f,progress),r=std::max(0.f,1-p);
        return {FromX+(CenterAtContactX()-FromX)*p,
            ContactY+(FromY-ContactY)*r*r*r-96.f*p*r*r};
    }
    float PassSeconds(float furthestPaintedLeft)const {
        return Speed()>0?std::max(0.f,(CenterAtContactX()+RadiusX-furthestPaintedLeft+2)/Speed()):0;
    }
    float Clearance(float paintedTop)const{return paintedTop-(ContactY+RadiusY);}
    bool Valid()const {
        return Measured&&std::isfinite(FromX)&&std::isfinite(FromY)&&std::isfinite(ContactX)
            &&std::isfinite(ContactY)&&std::isfinite(FlightSeconds)&&std::isfinite(RadiusX)
            &&std::isfinite(RadiusY)&&FlightSeconds>0&&RadiusX>0&&RadiusY>0&&Speed()>0;
    }
};
} // namespace Malediction
