#pragma once

#include <cmath>

namespace LateBrake::PhysicsResearch {

// Force on chassis in a wheel-aligned frame; positive spin rolls forward.
// A positive slip-power component dissipates mechanical energy. A negative
// component returns energy to the mechanical system (e.g. stored elastic
// energy or inconsistent observations). Never silently rectify it into heat.
struct ContactSlipEnergyInput {
    double forwardMps = 0.0;
    double lateralMps = 0.0;
    double angularRadS = 0.0;
    double radiusM = 0.0;
    double longitudinalForceN = 0.0;
    double lateralForceN = 0.0;
    double seconds = 0.0;
    bool contact = false;
};

struct ContactSlipEnergyResult {
    bool valid = false;
    bool passive = false;
    double longitudinalSlipMps = 0.0;
    double lateralSlipMps = 0.0;
    double bodyWorkJ = 0.0;
    double wheelWorkJ = 0.0;
    double longitudinalDissipationJ = 0.0;
    double lateralDissipationJ = 0.0;
    double netDissipationJ = 0.0;
    double positiveAxisDissipationJ = 0.0;
    double returnedAxisEnergyJ = 0.0;
    double balanceResidualJ = 0.0;
};

inline bool ContactEnergyBounded(double x, double lo, double hi) noexcept {
    return std::isfinite(x) && x >= lo && x <= hi;
}

// Constant force and velocity over the interval. This is a diagnostic ledger,
// not a tire force law, thermal calibration, or sensor authentication.
inline ContactSlipEnergyResult ReviewContactSlipEnergy(const ContactSlipEnergyInput& s) noexcept {
    if (!ContactEnergyBounded(s.forwardMps, -200.0, 200.0) ||
        !ContactEnergyBounded(s.lateralMps, -200.0, 200.0) ||
        !ContactEnergyBounded(s.angularRadS, -3000.0, 3000.0) ||
        !ContactEnergyBounded(s.radiusM, 0.05, 1.0) ||
        !ContactEnergyBounded(s.longitudinalForceN, -250000.0, 250000.0) ||
        !ContactEnergyBounded(s.lateralForceN, -250000.0, 250000.0) ||
        !ContactEnergyBounded(s.seconds, 1.0e-8, 0.1) || !s.contact) return {};
    ContactSlipEnergyResult out{};
    const double rimMps = s.angularRadS * s.radiusM;
    out.longitudinalSlipMps = rimMps - s.forwardMps;
    out.lateralSlipMps = -s.lateralMps;
    out.bodyWorkJ = (s.longitudinalForceN * s.forwardMps + s.lateralForceN * s.lateralMps) * s.seconds;
    out.wheelWorkJ = -s.longitudinalForceN * rimMps * s.seconds;
    out.longitudinalDissipationJ = s.longitudinalForceN * out.longitudinalSlipMps * s.seconds;
    out.lateralDissipationJ = s.lateralForceN * out.lateralSlipMps * s.seconds;
    out.netDissipationJ = out.longitudinalDissipationJ + out.lateralDissipationJ;
    const auto positive = [](double x) noexcept { return x > 0.0 ? x : 0.0; };
    out.positiveAxisDissipationJ = positive(out.longitudinalDissipationJ) + positive(out.lateralDissipationJ);
    out.returnedAxisEnergyJ = positive(-out.longitudinalDissipationJ) + positive(-out.lateralDissipationJ);
    out.balanceResidualJ = out.bodyWorkJ + out.wheelWorkJ + out.netDissipationJ;
    out.passive = out.netDissipationJ >= 0.0;
    out.valid = true;
    return out;
}

// Neumaier compensated summation for long telemetry stints with cancellation.
// No allocation and no acceptance of invalid contact frames.
class ContactEnergySum {
public:
    bool Add(double x) noexcept {
        if (!std::isfinite(x)) return false;
        const double next = sum_ + x;
        const double correction = correction_ + (std::abs(sum_) >= std::abs(x)
            ? (sum_ - next) + x : (x - next) + sum_);
        if (!std::isfinite(next) || !std::isfinite(correction) || !std::isfinite(next + correction)) return false;
        sum_ = next;
        correction_ = correction;
        return true;
    }
    double Value() const noexcept { return sum_ + correction_; }
private:
    double sum_ = 0.0;
    double correction_ = 0.0;
};

} // namespace LateBrake::PhysicsResearch
