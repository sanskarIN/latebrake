#pragma once

#include <algorithm>
#include <cmath>

namespace LateBrake::PhysicsResearch {

// SI units throughout. Both shafts are expressed on the same side of any
// ideal gear ratio. External torques and friction capacity are held constant
// over a step. This model does not apply forces to the Unreal pawn.
struct ClutchShaftState {
    double drivingRadS = 0.0;
    double drivenRadS = 0.0;
};

struct ClutchStepInput {
    double drivingInertiaKgM2 = 0.25;
    double drivenInertiaKgM2 = 1.0;
    double drivingTorqueNm = 0.0;
    double drivenTorqueNm = 0.0;
    double capacityNm = 0.0;
    double seconds = 0.0;
};

struct ClutchStepResult {
    bool valid = false;
    bool lockedAtEnd = false;
    ClutchShaftState next{};
    double transmittedImpulseNms = 0.0;
    double slippingSeconds = 0.0;
    double frictionHeatJ = 0.0;
    double drivingExternalWorkJ = 0.0;
    double drivenExternalWorkJ = 0.0;
    double initialEnergyJ = 0.0;
    double finalEnergyJ = 0.0;
    double energyResidualJ = 0.0;
    double momentumResidualNms = 0.0;
};

inline bool ClutchBounded(double x, double lo, double hi) noexcept {
    return std::isfinite(x) && x >= lo && x <= hi;
}

inline bool ValidClutchStep(const ClutchShaftState& s,
                            const ClutchStepInput& p) noexcept {
    return ClutchBounded(s.drivingRadS, -5000.0, 5000.0) &&
           ClutchBounded(s.drivenRadS, -5000.0, 5000.0) &&
           ClutchBounded(p.drivingInertiaKgM2, 0.001, 10000.0) &&
           ClutchBounded(p.drivenInertiaKgM2, 0.001, 10000.0) &&
           ClutchBounded(p.drivingTorqueNm, -100000.0, 100000.0) &&
           ClutchBounded(p.drivenTorqueNm, -100000.0, 100000.0) &&
           ClutchBounded(p.capacityNm, 0.0, 100000.0) &&
           ClutchBounded(p.seconds, 1.0e-8, 0.1);
}

inline double ClutchEnergy(const ClutchShaftState& s,
                           const ClutchStepInput& p) noexcept {
    return 0.5 * (p.drivingInertiaKgM2 * s.drivingRadS * s.drivingRadS +
                  p.drivenInertiaKgM2 * s.drivenRadS * s.drivenRadS);
}

// Coulomb clutch complementarity, solved analytically in at most two
// segments. A slipping segment can reach synchronism once; at that instant
// the shafts either lock or reverse slip under excessive external demand.
// No timestep-dependent friction overshoot or artificial locking impulse.
inline ClutchStepResult AdvanceClutch(const ClutchShaftState& initial,
                                     const ClutchStepInput& p) noexcept {
    if (!ValidClutchStep(initial, p)) return {};
    ClutchStepResult out{};
    out.next = initial;
    out.initialEnergyJ = ClutchEnergy(initial, p);
    const double ia = p.drivingInertiaKgM2;
    const double ib = p.drivenInertiaKgM2;
    const double inv = 1.0 / ia + 1.0 / ib;
    const double freeRelativeAccel = p.drivingTorqueNm / ia - p.drivenTorqueNm / ib;
    const double holdTorque = freeRelativeAccel / inv;
    const auto advance = [&](double duration, double torque, bool slipping) noexcept {
        const double oldA = out.next.drivingRadS;
        const double oldB = out.next.drivenRadS;
        const double newA = oldA + (p.drivingTorqueNm - torque) / ia * duration;
        const double newB = oldB + (p.drivenTorqueNm + torque) / ib * duration;
        out.drivingExternalWorkJ += p.drivingTorqueNm * (oldA + newA) * 0.5 * duration;
        out.drivenExternalWorkJ += p.drivenTorqueNm * (oldB + newB) * 0.5 * duration;
        out.transmittedImpulseNms += torque * duration;
        if (slipping) {
            out.slippingSeconds += duration;
            out.frictionHeatJ += std::abs(torque) *
                (std::abs(oldA - oldB) + std::abs(newA - newB)) * 0.5 * duration;
        }
        out.next = {newA, newB};
    };
    double remaining = p.seconds;
    const double initialSlip = initial.drivingRadS - initial.drivenRadS;
    bool synchronized = initialSlip == 0.0;
    if (!synchronized) {
        const double torque = std::copysign(p.capacityNm, initialSlip);
        const double relativeAccel = freeRelativeAccel - inv * torque;
        // Only divide when acceleration actually points toward zero.
        const bool approaching = (initialSlip > 0.0 && relativeAccel < 0.0) ||
                                 (initialSlip < 0.0 && relativeAccel > 0.0);
        const double hit = approaching ? -initialSlip / relativeAccel : remaining;
        synchronized = approaching && hit <= remaining;
        const double duration = synchronized ? hit : remaining;
        advance(duration, torque, true);
        remaining = std::max(0.0, remaining - duration);
        if (synchronized) {
            // Eliminate round-off in the relative velocity while conserving
            // angular momentum at the analytically located synchronization.
            const double common = (ia * out.next.drivingRadS + ib * out.next.drivenRadS) / (ia + ib);
            out.next = {common, common};
        }
    }
    if (synchronized) {
        if (std::abs(holdTorque) <= p.capacityNm) {
            if (remaining > 0.0) {
                advance(remaining, holdTorque, false);
                const double common = (ia * out.next.drivingRadS + ib * out.next.drivenRadS) / (ia + ib);
                out.next = {common, common};
            }
            out.lockedAtEnd = true;
        } else if (remaining > 0.0) {
            advance(remaining, std::copysign(p.capacityNm, holdTorque), true);
        }
    }
    if (!ClutchBounded(out.next.drivingRadS, -5000.0, 5000.0) ||
        !ClutchBounded(out.next.drivenRadS, -5000.0, 5000.0)) return {};
    out.finalEnergyJ = ClutchEnergy(out.next, p);
    out.energyResidualJ = out.finalEnergyJ - out.initialEnergyJ -
        out.drivingExternalWorkJ - out.drivenExternalWorkJ + out.frictionHeatJ;
    out.momentumResidualNms = ia * (out.next.drivingRadS - initial.drivingRadS) +
        ib * (out.next.drivenRadS - initial.drivenRadS) -
        (p.drivingTorqueNm + p.drivenTorqueNm) * p.seconds;
    out.valid = true;
    return out;
}

// Reflect the driven shaft through a signed, ideal ratio w_input / w_output.
// The caller must not change this ratio while retaining a reflected state.
struct ClutchReflectedShaft {
    bool valid = false;
    double inertiaKgM2 = 0.0;
    double speedRadS = 0.0;
    double torqueNm = 0.0;
};

inline ClutchReflectedShaft ReflectClutchShaft(double ratio, double inertia,
                                              double speed, double torque) noexcept {
    if (!ClutchBounded(std::abs(ratio), 0.01, 100.0) ||
        !ClutchBounded(inertia, 0.001, 10000.0) ||
        !ClutchBounded(speed, -5000.0, 5000.0) ||
        !ClutchBounded(torque, -100000.0, 100000.0)) return {};
    return {true, inertia / (ratio * ratio), ratio * speed, torque / ratio};
}

} // namespace LateBrake::PhysicsResearch
