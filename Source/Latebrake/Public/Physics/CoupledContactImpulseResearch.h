#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace LateBrake::PhysicsResearch {
// Virtual wheel-aligned contact patch, SI units. One effective translational
// mass and one rotational inertia; not a replacement for a full rigid chassis.
// External shaft torque is signed work input, not an automatic brake command.
struct CoupledContactParameters {
    double massKg = 350.0;
    double inertiaKgM2 = 1.4;
    double radiusM = 0.32;
    double regularizationMps = 0.15;
};
struct CoupledContactState {
    double forwardMps = 0.0;
    double lateralMps = 0.0;
    double angularRadS = 0.0;
};
struct CoupledContactInput {
    double seconds = 0.0;
    double normalN = 0.0;
    double friction = 0.0;
    double externalForwardN = 0.0;
    double externalLateralN = 0.0;
    double shaftTorqueNm = 0.0;
    bool contact = false;
};
struct CoupledContactResult {
    bool valid = false;
    CoupledContactState next{};
    double forwardImpulseNs = 0.0;
    double lateralImpulseNs = 0.0;
    double meanForwardN = 0.0;
    double meanLateralN = 0.0;
    double slipBeforeMps = 0.0;
    double slipAfterMps = 0.0;
    double externalWorkJ = 0.0;
    double physicalDissipationJ = 0.0; // implicit endpoint quadrature
    double numericalDissipationJ = 0.0; // not physical tire heat
    double startEnergyJ = 0.0;
    double endEnergyJ = 0.0;
    double energyResidualJ = 0.0;
    double impulseResidualNs = 0.0;
    unsigned iterations = 0;
};
namespace coupled_detail {
inline bool In(double x,double lo,double hi) noexcept {
    return std::isfinite(x) && x>=lo && x<=hi;
}
inline bool StateValid(const CoupledContactState& s) noexcept {
    return In(s.forwardMps,-200,200) && In(s.lateralMps,-200,200) &&
        In(s.angularRadS,-3000,3000);
}
inline double Energy(const CoupledContactParameters& p,const CoupledContactState& s) noexcept {
    return 0.5*(p.massKg*(s.forwardMps*s.forwardMps+s.lateralMps*s.lateralMps)+
        p.inertiaKgM2*s.angularRadS*s.angularRadS);
}
inline void Kick(const CoupledContactParameters& p,const CoupledContactInput& u,
                 double dt,CoupledContactState& s) noexcept {
    s.forwardMps+=dt*u.externalForwardN/p.massKg;
    s.lateralMps+=dt*u.externalLateralN/p.massKg;
    s.angularRadS+=dt*u.shaftTorqueNm/p.inertiaKgM2;
}
} // namespace coupled_detail
inline bool ValidCoupledContactParameters(const CoupledContactParameters& p) noexcept {
    using coupled_detail::In;
    return In(p.massKg,10,5000) && In(p.inertiaKgM2,0.02,100) &&
        In(p.radiusM,0.05,1) && In(p.regularizationMps,0.001,10);
}
inline bool ValidCoupledContactInput(const CoupledContactInput& u) noexcept {
    using coupled_detail::In;
    return In(u.seconds,1e-6,0.05) && In(u.normalN,0,100000) && In(u.friction,0,4) &&
        In(u.externalForwardN,-250000,250000) && In(u.externalLateralN,-250000,250000) &&
        In(u.shaftTorqueNm,-20000,20000) && (u.contact || u.normalN==0);
}
// External half-kicks surround an implicit contact impulse. For slip vector
// u=(r*omega-vx,-vy), F=C*u/sqrt(v0^2+|u|^2). Contact mobility is diagonal:
// A=(1/m+r^2/I,1/m). The scalar lambda equation is strictly increasing,
// lambda*sqrt(v0^2+sum(u_free/(1+dt*A*lambda))^2)=C. Bisection cannot
// jump to a nonphysical root. The contact-only step cannot reverse slip.
inline CoupledContactResult AdvanceCoupledContact(const CoupledContactParameters& p,
    const CoupledContactState& initial,const CoupledContactInput& u) noexcept {
    using namespace coupled_detail;
    if (!ValidCoupledContactParameters(p) || !ValidCoupledContactInput(u) ||
        !StateValid(initial)) return {};
    CoupledContactResult out{};
    out.startEnergyJ=Energy(p,initial);
    auto s=initial;
    Kick(p,u,u.seconds*0.5,s);
    if (!StateValid(s)) return {};
    const double freeEnergy=Energy(p,s);
    const double sx=p.radiusM*s.angularRadS-s.forwardMps,sy=-s.lateralMps;
    const double ax=1/p.massKg+p.radiusM*p.radiusM/p.inertiaKgM2,ay=1/p.massKg;
    const double capacity=u.contact?u.normalN*u.friction:0;
    out.slipBeforeMps=std::hypot(sx,sy);
    double lambda=0;
    if (capacity>0 && out.slipBeforeMps>0) {
        double lo=0,hi=capacity/p.regularizationMps;
        for (unsigned k=0;k<56;++k) {
            const double mid=lo+(hi-lo)*0.5;
            const double x=sx/(1+u.seconds*ax*mid),y=sy/(1+u.seconds*ay*mid);
            const double f=mid*std::hypot(p.regularizationMps,std::hypot(x,y));
            if (f>capacity) hi=mid; else lo=mid;
        }
        lambda=lo+(hi-lo)*0.5;
        out.iterations=56;
    }
    const double fx=lambda*sx/(1+u.seconds*ax*lambda);
    const double fy=lambda*sy/(1+u.seconds*ay*lambda);
    const double jx=fx*u.seconds,jy=fy*u.seconds;
    s.forwardMps+=jx/p.massKg;
    s.lateralMps+=jy/p.massKg;
    s.angularRadS-=p.radiusM*jx/p.inertiaKgM2;
    const double postX=p.radiusM*s.angularRadS-s.forwardMps,postY=-s.lateralMps;
    out.slipAfterMps=std::hypot(postX,postY);
    const double contactEnergy=Energy(p,s);
    // The quadratic identity uses the implicit endpoint slip plus a separate
    // nonnegative numerical loss. Neither can be counted twice as tire heat.
    out.physicalDissipationJ=jx*postX+jy*postY;
    out.numericalDissipationJ=0.5*(ax*jx*jx+ay*jy*jy);
    const double denominator=std::hypot(p.regularizationMps,out.slipAfterMps);
    out.impulseResidualNs=std::hypot(jx-u.seconds*capacity*postX/denominator,
                                    jy-u.seconds*capacity*postY/denominator);
    Kick(p,u,u.seconds*0.5,s);
    if (!StateValid(s)) return {};
    out.endEnergyJ=Energy(p,s);
    out.externalWorkJ=(freeEnergy-out.startEnergyJ)+(out.endEnergyJ-contactEnergy);
    out.energyResidualJ=out.endEnergyJ-out.startEnergyJ-out.externalWorkJ+
        out.physicalDissipationJ+out.numericalDissipationJ;
    const double tolerance=1e-8*(1+u.seconds*capacity);
    if (!std::isfinite(out.energyResidualJ) || out.impulseResidualNs>tolerance ||
        out.physicalDissipationJ < -tolerance || std::hypot(jx,jy)>u.seconds*capacity+tolerance)
        return {};
    // Avoid a tiny negative roundoff being exported as heat. Preserve energy
    // residual computed from the signed value for audit purposes.
    out.physicalDissipationJ=std::max(0.0,out.physicalDissipationJ);
    out.next=s;
    out.forwardImpulseNs=jx; out.lateralImpulseNs=jy;
    out.meanForwardN=fx; out.meanLateralN=fy;
    out.valid=true;
    return out;
}
} // namespace LateBrake::PhysicsResearch
