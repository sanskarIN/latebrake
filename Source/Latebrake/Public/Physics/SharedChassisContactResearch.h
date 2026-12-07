#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace LateBrake::PhysicsResearch {
// One virtual planar rigid chassis with four wheel rotors. SI units, fixed
// body basis within a step, no pose integration or contact detection. Wheel
// geometry order is FL, FR, RL, RR. No actual Unreal force authority.
struct SharedWheelGeometry {
    double xM=1.2, yM=0.8, radiusM=0.32, inertiaKgM2=1.4;
};
struct SharedChassisParameters {
    double massKg=1400, yawInertiaKgM2=2400, slipRegularizationMps=0.15;
    std::array<SharedWheelGeometry,4> wheel{{{1.2,0.8,0.32,1.4},{1.2,-0.8,0.32,1.4},
        {-1.4,0.8,0.32,1.4},{-1.4,-0.8,0.32,1.4}}};
};
struct SharedChassisState {
    double vx=0, vy=0, yawRadS=0;
    std::array<double,4> spinRadS{};
};
struct SharedWheelInput {
    double steerRad=0, normalN=0, friction=0, shaftTorqueNm=0;
    bool contact=false;
};
struct SharedChassisInput {
    double seconds=0, externalXN=0, externalYN=0, externalYawNm=0;
    std::array<SharedWheelInput,4> wheel{};
};
struct SharedWheelLedger {
    double longitudinalImpulseNs=0, lateralImpulseNs=0;
    double bodyXImpulseNs=0, bodyYImpulseNs=0, yawImpulseNms=0;
    double physicalDissipationJ=0, numericalDissipationJ=0;
};
struct SharedChassisResult {
    bool valid=false;
    SharedChassisState next{};
    std::array<SharedWheelLedger,4> wheel{};
    double startEnergyJ=0, endEnergyJ=0, externalWorkJ=0;
    double physicalDissipationJ=0, numericalDissipationJ=0, energyResidualJ=0;
};
namespace shared_contact_detail {
inline bool In(double v,double lo,double hi) noexcept {return std::isfinite(v)&&v>=lo&&v<=hi;}
inline bool StateValid(const SharedChassisState& s) noexcept {
    if(!In(s.vx,-200,200)||!In(s.vy,-200,200)||!In(s.yawRadS,-30,30))return false;
    for(double w:s.spinRadS)if(!In(w,-3000,3000))return false;
    return true;
}
inline double Energy(const SharedChassisParameters& p,const SharedChassisState& s) noexcept {
    double e=p.massKg*(s.vx*s.vx+s.vy*s.vy)+p.yawInertiaKgM2*s.yawRadS*s.yawRadS;
    for(std::size_t i=0;i<4;++i)e+=p.wheel[i].inertiaKgM2*s.spinRadS[i]*s.spinRadS[i];
    return 0.5*e;
}
inline void Kick(const SharedChassisParameters& p,const SharedChassisInput& u,double h,SharedChassisState& s) noexcept {
    s.vx+=h*u.externalXN/p.massKg;s.vy+=h*u.externalYN/p.massKg;
    s.yawRadS+=h*u.externalYawNm/p.yawInertiaKgM2;
    for(std::size_t i=0;i<4;++i)s.spinRadS[i]+=h*u.wheel[i].shaftTorqueNm/p.wheel[i].inertiaKgM2;
}
struct Pair {double x=0,y=0;};
struct Mobility {double a=0,b=0,d=0,det=0;};
inline Pair SlipAfter(const Mobility& A,Pair free,double t) noexcept {
    const double denom=1+t*(A.a+A.d)+t*t*A.det;
    return {((1+t*A.d)*free.x-t*A.b*free.y)/denom,
            ((1+t*A.a)*free.y-t*A.b*free.x)/denom};
}
// An implicit block contact step on the shared generalized mass. Steering
// induces off-diagonal slip mobility through the yaw moment arms.
inline bool Contact(const SharedChassisParameters& p,const SharedChassisInput& u,std::size_t i,
    double h,SharedChassisState& s,SharedWheelLedger& ledger) noexcept {
    const auto& g=p.wheel[i];const auto& w=u.wheel[i];
    const double cap=w.contact?w.normalN*w.friction:0;
    if(cap==0)return true;
    const double c=std::cos(w.steerRad),n=std::sin(w.steerRad);
    const double armX=g.xM*n-g.yM*c,armY=g.xM*c+g.yM*n;
    const double invM=1/p.massKg,invI=1/p.yawInertiaKgM2,rot=g.radiusM*g.radiusM/g.inertiaKgM2;
    const Mobility A{invM+rot+armX*armX*invI,armX*armY*invI,
        invM+armY*armY*invI,(invM+rot)*invM+(invM+rot)*armY*armY*invI+invM*armX*armX*invI};
    const Pair free{g.radiusM*s.spinRadS[i]-c*s.vx-n*s.vy-armX*s.yawRadS,
                    n*s.vx-c*s.vy-armY*s.yawRadS};
    if(free.x==0&&free.y==0)return true;
    double lo=0,hi=cap/p.slipRegularizationMps;
    for(unsigned k=0;k<56;++k){
        const double l=lo+(hi-lo)*0.5;const auto v=SlipAfter(A,free,h*l);
        if(l*std::hypot(p.slipRegularizationMps,std::hypot(v.x,v.y))>cap)hi=l;else lo=l;
    }
    const double l=lo+(hi-lo)*0.5;const auto v=SlipAfter(A,free,h*l);
    const double jx=h*l*v.x,jy=h*l*v.y,bx=c*jx-n*jy,by=n*jx+c*jy;
    const double yaw=armX*jx+armY*jy;
    s.vx+=bx*invM;s.vy+=by*invM;s.yawRadS+=yaw*invI;
    s.spinRadS[i]-=g.radiusM*jx/g.inertiaKgM2;
    const Pair after{g.radiusM*s.spinRadS[i]-c*s.vx-n*s.vy-armX*s.yawRadS,
                     n*s.vx-c*s.vy-armY*s.yawRadS};
    const double denom=std::hypot(p.slipRegularizationMps,std::hypot(after.x,after.y));
    const double residual=std::hypot(jx-h*cap*after.x/denom,jy-h*cap*after.y/denom);
    const double physical=jx*after.x+jy*after.y;
    // Evaluate positive quadratic form via generalized momentum increments.
    const double numeric=0.5*(invM*(bx*bx+by*by)+invI*yaw*yaw+rot*jx*jx);
    const double tol=1e-8*(1+h*cap);
    if(!StateValid(s)||!std::isfinite(residual)||residual>tol||physical< -tol||std::hypot(jx,jy)>h*cap+tol)return false;
    ledger.longitudinalImpulseNs+=jx;ledger.lateralImpulseNs+=jy;
    ledger.bodyXImpulseNs+=bx;ledger.bodyYImpulseNs+=by;ledger.yawImpulseNms+=yaw;
    ledger.physicalDissipationJ+=std::max(0.0,physical);ledger.numericalDissipationJ+=numeric;
    return true;
}
} // namespace shared_contact_detail
inline bool ValidSharedChassis(const SharedChassisParameters& p,const SharedChassisInput& u) noexcept {
    using shared_contact_detail::In;
    if(!In(p.massKg,100,10000)||!In(p.yawInertiaKgM2,50,50000)||!In(p.slipRegularizationMps,0.001,10)||
       !In(u.seconds,1e-6,0.05)||!In(u.externalXN,-250000,250000)||!In(u.externalYN,-250000,250000)||
       !In(u.externalYawNm,-250000,250000))return false;
    for(std::size_t i=0;i<4;++i){const auto& g=p.wheel[i];const auto& w=u.wheel[i];
        if(!In(g.xM,-5,5)||!In(g.yM,-3,3)||!In(g.radiusM,0.05,1)||!In(g.inertiaKgM2,0.02,100)||
           !In(w.steerRad,-1.5,1.5)||!In(w.normalN,0,100000)||!In(w.friction,0,4)||
           !In(w.shaftTorqueNm,-20000,20000)||(!w.contact&&w.normalN!=0))return false;
    }return true;
}
// Palindromic forward/reverse block sweeps reduce directional ordering bias.
// Each wheel gets two half-duration impulses. This is an operator-split
// approximation, not a simultaneous four-contact complementarity solve.
inline SharedChassisResult AdvanceSharedChassis(const SharedChassisParameters& p,
    const SharedChassisState& initial,const SharedChassisInput& u) noexcept {
    using namespace shared_contact_detail;
    if(!ValidSharedChassis(p,u)||!StateValid(initial))return {};
    SharedChassisResult out{};auto s=initial;
    out.startEnergyJ=Energy(p,s);const double h=u.seconds*0.5;
    Kick(p,u,h,s);if(!StateValid(s))return {};
    const double freeEnergy=Energy(p,s);
    for(std::size_t k=0;k<8;++k){const std::size_t i=k<4?k:7-k;
        if(!Contact(p,u,i,h,s,out.wheel[i]))return {};
    }
    const double contactEnergy=Energy(p,s);Kick(p,u,h,s);if(!StateValid(s))return {};
    out.endEnergyJ=Energy(p,s);out.externalWorkJ=freeEnergy-out.startEnergyJ+out.endEnergyJ-contactEnergy;
    for(const auto& w:out.wheel){out.physicalDissipationJ+=w.physicalDissipationJ;out.numericalDissipationJ+=w.numericalDissipationJ;}
    out.energyResidualJ=out.endEnergyJ-out.startEnergyJ-out.externalWorkJ+out.physicalDissipationJ+out.numericalDissipationJ;
    if(!std::isfinite(out.energyResidualJ)||std::abs(out.energyResidualJ)>1e-9*(1+out.startEnergyJ+out.endEnergyJ+std::abs(out.externalWorkJ)))return {};
    out.next=s;out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
