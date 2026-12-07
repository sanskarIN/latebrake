#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace LateBrake::TrackResearch {
// Virtual track surface only. Fractions represent coverage, not a measurement
// of actual asphalt grip. Rates are held constant over one simulation step.
struct RubberParameters {
    double depositionPerJoulePerM2 = 2e-6;
    double rainRemovalPerMm = 0.03;
    double agingPerSecond = 0.00002;
    double dustDepositPerSecond = 0.0001;
    double dustSweepPerJoulePerM2 = 3e-6;
    double dustWashPerMm = 0.06;
    double dryRubberGain = 0.16;
    double wetRubberLoss = 0.22;
    double dustGripLoss = 0.25;
};
struct RubberState {
    double rubber = 0.0;
    double dust = 0.0;
};
struct RubberForcing {
    double slipPowerWPerM2 = 0.0; // aggregate dissipative contact power / cell area
    double rainMmPerHour = 0.0;
    double wetness = 0.0;
};
struct RubberStep {
    bool valid = false;
    RubberState next{};
    double gripMultiplier = 0.0;
    double rubberDeposited = 0.0;
    double rubberRemoved = 0.0;
    double dustDeposited = 0.0;
    double dustRemoved = 0.0;
};
namespace rubber_detail {
inline bool In(double v, double lo, double hi) noexcept {
    return std::isfinite(v) && v >= lo && v <= hi;
}
struct Coverage {
    double end = 0.0;
    double deposited = 0.0;
    double removed = 0.0;
};
// Solve x' = a(1-x)-b*x exactly. Integrate both fluxes independently of
// the end state; a series protects the time integral for tiny rate*dt.
inline Coverage Evolve(double x, double a, double b, double dt) noexcept {
    const double rate = a+b;
    if (rate == 0.0) return {x,0.0,0.0};
    const double q = rate*dt;
    const double f = -std::expm1(-q);
    const double target = a/rate;
    const double end = std::clamp(x+(target-x)*f,0.0,1.0);
    const double blend = q < 1e-4 ? q*(0.5-q*(1.0/6.0-q*(1.0/24.0-q/120.0)))
                                 : 1.0-f/q;
    const double mean = std::clamp(x+(target-x)*blend,0.0,1.0);
    return {end,a*(1.0-mean)*dt,b*mean*dt};
}
} // namespace rubber_detail
inline bool ValidRubberParameters(const RubberParameters& p) noexcept {
    using rubber_detail::In;
    return In(p.depositionPerJoulePerM2,0,0.01) && In(p.rainRemovalPerMm,0,10) &&
        In(p.agingPerSecond,0,1) && In(p.dustDepositPerSecond,0,1) &&
        In(p.dustSweepPerJoulePerM2,0,0.01) && In(p.dustWashPerMm,0,10) &&
        In(p.dryRubberGain,0,0.5) && In(p.wetRubberLoss,0,0.5) &&
        In(p.dustGripLoss,0,0.4);
}
inline bool ValidRubberState(const RubberState& s) noexcept {
    return rubber_detail::In(s.rubber,0,1) && rubber_detail::In(s.dust,0,1);
}
inline bool ValidRubberForcing(const RubberForcing& f) noexcept {
    using rubber_detail::In;
    return In(f.slipPowerWPerM2,0,1e6) && In(f.rainMmPerHour,0,300) && In(f.wetness,0,1);
}
inline RubberStep AdvanceRubber(const RubberParameters& p, const RubberState& s,
                                const RubberForcing& f, double dt) noexcept {
    if (!ValidRubberParameters(p) || !ValidRubberState(s) || !ValidRubberForcing(f) ||
        !rubber_detail::In(dt,1e-6,10)) return {};
    const double rain = f.rainMmPerHour/3600.0;
    const auto rubber = rubber_detail::Evolve(s.rubber,
        p.depositionPerJoulePerM2*f.slipPowerWPerM2*(1-f.wetness),
        p.agingPerSecond+p.rainRemovalPerMm*rain,dt);
    const auto dust = rubber_detail::Evolve(s.dust,p.dustDepositPerSecond,
        p.dustSweepPerJoulePerM2*f.slipPowerWPerM2+p.dustWashPerMm*rain,dt);
    const double grip = (1.0+rubber.end*((1-f.wetness)*p.dryRubberGain-
        f.wetness*p.wetRubberLoss))*(1.0-p.dustGripLoss*dust.end);
    return {true,{rubber.end,dust.end},grip,rubber.deposited,rubber.removed,
        dust.deposited,dust.removed};
}
// Fixed capacity, no allocation, transactional update across all active cells.
// Caller supplies per-cell aggregate power, already divided by surface area.
template<std::size_t N> struct RubberGrid {
    static_assert(N>0 && N<=256);
    std::array<RubberState,N> cells{};
    std::size_t active = N;
};
template<std::size_t N> struct RubberGridStep {
    bool valid = false;
    RubberGrid<N> next{};
    std::array<RubberStep,N> reviews{};
};
template<std::size_t N> RubberGridStep<N> AdvanceRubberGrid(const RubberParameters& p,
    const RubberGrid<N>& grid,const std::array<RubberForcing,N>& forcing,double dt) noexcept {
    if (grid.active==0 || grid.active>N) return {};
    RubberGridStep<N> out{};
    out.next=grid;
    for (std::size_t i=0;i<grid.active;++i) {
        out.reviews[i]=AdvanceRubber(p,grid.cells[i],forcing[i],dt);
        if (!out.reviews[i].valid) return {};
        out.next.cells[i]=out.reviews[i].next;
    }
    out.valid=true;
    return out;
}
} // namespace LateBrake::TrackResearch
