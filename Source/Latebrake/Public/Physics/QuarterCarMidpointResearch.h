#pragma once

#include <algorithm>
#include <cmath>

namespace LateBrake::PhysicsResearch {

// Linear, engine-neutral quarter-car model. Displacements are deviations from
// static equilibrium, positive upward. The tire remains in compressive contact;
// a predicted unloading event invalidates the step rather than pulling the road.
struct QuarterCarParameters {
    double sprungMassKg = 300.0;
    double unsprungMassKg = 40.0;
    double springNPerM = 32000.0;
    double damperNsPerM = 2800.0;
    double tireSpringNPerM = 220000.0;
    double tireDamperNsPerM = 150.0;
    double gravityMps2 = 9.80665;
};
struct QuarterCarState {
    double sprungMeters = 0.0;
    double unsprungMeters = 0.0;
    double sprungMps = 0.0;
    double unsprungMps = 0.0;
};
struct QuarterCarInput {
    double seconds = 0.0;
    double roadStartMeters = 0.0;
    double roadMps = 0.0; // road input is affine in time over this step
    double bodyForceN = 0.0; // additional external force relative to equilibrium
};
struct QuarterCarResult {
    bool valid = false;
    bool contactLost = false;
    QuarterCarState next{};
    double startEnergyJ = 0.0;
    double endEnergyJ = 0.0;
    double suspensionHeatJ = 0.0;
    double tireHeatJ = 0.0;
    double roadWorkJ = 0.0;
    double bodyWorkJ = 0.0;
    double energyResidualJ = 0.0;
    double startNormalN = 0.0;
    double midpointNormalN = 0.0;
    double endNormalN = 0.0;
    double midpointBodyAccelerationMps2 = 0.0;
    double midpointWheelAccelerationMps2 = 0.0;
};
namespace quarter_detail {
inline bool In(double x, double lo, double hi) noexcept {
    return std::isfinite(x) && x >= lo && x <= hi;
}
inline bool ValidState(const QuarterCarState& s) noexcept {
    return In(s.sprungMeters,-5,5) && In(s.unsprungMeters,-5,5) &&
           In(s.sprungMps,-100,100) && In(s.unsprungMps,-100,100);
}
inline double Energy(const QuarterCarParameters& p, const QuarterCarState& s,
                     double road) noexcept {
    const double suspension = s.sprungMeters-s.unsprungMeters;
    const double tire = s.unsprungMeters-road;
    return 0.5*(p.sprungMassKg*s.sprungMps*s.sprungMps +
        p.unsprungMassKg*s.unsprungMps*s.unsprungMps +
        p.springNPerM*suspension*suspension + p.tireSpringNPerM*tire*tire);
}
inline double TireIncrement(const QuarterCarParameters& p, const QuarterCarState& s,
                            double road, double roadSpeed) noexcept {
    return -p.tireSpringNPerM*(s.unsprungMeters-road) -
           p.tireDamperNsPerM*(s.unsprungMps-roadSpeed);
}
} // namespace quarter_detail

inline bool ValidQuarterCarParameters(const QuarterCarParameters& p) noexcept {
    using quarter_detail::In;
    return In(p.sprungMassKg,10,2000) && In(p.unsprungMassKg,5,500) &&
        In(p.springNPerM,100,1e7) && In(p.damperNsPerM,0,1e6) &&
        In(p.tireSpringNPerM,100,1e7) && In(p.tireDamperNsPerM,0,1e6) &&
        In(p.gravityMps2,1,30);
}

// Implicit midpoint solves a symmetric positive definite 2x2 system for
// midpoint velocities. Position and velocity updates share those velocities,
// giving an exact discrete quadratic energy identity in exact arithmetic.
inline QuarterCarResult AdvanceQuarterCar(const QuarterCarParameters& p,
    const QuarterCarState& initial, const QuarterCarInput& u) noexcept {
    using quarter_detail::In;
    using quarter_detail::Energy;
    using quarter_detail::TireIncrement;
    if (!ValidQuarterCarParameters(p) || !quarter_detail::ValidState(initial) ||
        !In(u.seconds,1e-6,0.05) || !In(u.roadStartMeters,-5,5) ||
        !In(u.roadMps,-30,30) || !In(u.bodyForceN,-1e5,1e5)) return {};
    const double dt = u.seconds;
    const double half = dt*0.5;
    const double roadMid = u.roadStartMeters+half*u.roadMps;
    const double roadEnd = u.roadStartMeters+dt*u.roadMps;
    if (!In(roadEnd,-5,5)) return {};
    const double preload = (p.sprungMassKg+p.unsprungMassKg)*p.gravityMps2;
    QuarterCarResult out;
    out.startNormalN = preload + TireIncrement(p,initial,u.roadStartMeters,u.roadMps);
    if (out.startNormalN < 0) { out.contactLost = true; return out; }
    const double ds = initial.sprungMeters-initial.unsprungMeters;
    const double springRate = p.damperNsPerM+half*p.springNPerM;
    const double tireRate = p.tireDamperNsPerM+half*p.tireSpringNPerM;
    const double a = p.sprungMassKg/half+springRate;
    const double b = p.unsprungMassKg/half+springRate+tireRate;
    const double r1 = p.sprungMassKg/half*initial.sprungMps-p.springNPerM*ds+u.bodyForceN;
    const double r2 = p.unsprungMassKg/half*initial.unsprungMps+p.springNPerM*ds-
        p.tireSpringNPerM*(initial.unsprungMeters-roadMid)+p.tireDamperNsPerM*u.roadMps;
    // Schur complement avoids subtracting two large nearly equal determinants.
    const double fraction = springRate/a;
    const double schur = p.unsprungMassKg/half+tireRate+springRate*(1.0-fraction);
    if (!(schur > 0) || !std::isfinite(b)) return {};
    const double vu = (r2+fraction*r1)/schur;
    const double vs = (r1+springRate*vu)/a;
    const QuarterCarState mid{initial.sprungMeters+half*vs, initial.unsprungMeters+half*vu,vs,vu};
    const QuarterCarState next{initial.sprungMeters+dt*vs,initial.unsprungMeters+dt*vu,
        2*vs-initial.sprungMps,2*vu-initial.unsprungMps};
    if (!quarter_detail::ValidState(next)) return {};
    const double tireForce = TireIncrement(p,mid,roadMid,u.roadMps);
    out.midpointNormalN = preload+tireForce;
    out.endNormalN = preload+TireIncrement(p,next,roadEnd,u.roadMps);
    if (out.midpointNormalN < 0 || out.endNormalN < 0) { out.contactLost = true; return out; }
    const double suspensionSpeed = vs-vu;
    const double tireSpeed = vu-u.roadMps;
    out.startEnergyJ = Energy(p,initial,u.roadStartMeters);
    out.endEnergyJ = Energy(p,next,roadEnd);
    out.suspensionHeatJ = dt*p.damperNsPerM*suspensionSpeed*suspensionSpeed;
    out.tireHeatJ = dt*p.tireDamperNsPerM*tireSpeed*tireSpeed;
    // Road work uses incremental force, consistent with equilibrium-relative energy.
    out.roadWorkJ = dt*tireForce*u.roadMps;
    out.bodyWorkJ = dt*u.bodyForceN*vs;
    out.energyResidualJ = out.endEnergyJ-out.startEnergyJ+out.suspensionHeatJ+
        out.tireHeatJ-out.roadWorkJ-out.bodyWorkJ;
    out.midpointBodyAccelerationMps2 = (next.sprungMps-initial.sprungMps)/dt;
    out.midpointWheelAccelerationMps2 = (next.unsprungMps-initial.unsprungMps)/dt;
    if (!std::isfinite(out.energyResidualJ)) return {};
    out.next = next;
    out.valid = true;
    return out;
}
} // namespace LateBrake::PhysicsResearch
