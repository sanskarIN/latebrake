#include "Physics/ClutchImpulseResearch.h"
#include "Physics/ContactSlipEnergyResearch.h"
#include "Physics/WheelSpeedPlausibilityResearch.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace LateBrake::PhysicsResearch;

#define REQUIRE(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "Requirement failed: %s at line %d\n", #expr, __LINE__); \
    std::abort(); } } while (false)

static bool Near(double a, double b, double tolerance = 1e-9) {
    return std::abs(a - b) <= tolerance * std::max({1.0, std::abs(a), std::abs(b)});
}

static void CheckBalance(const ClutchStepResult& r) {
    REQUIRE(r.valid);
    REQUIRE(r.frictionHeatJ >= 0.0);
    REQUIRE(std::abs(r.energyResidualJ) <= 1e-9 * std::max({1.0, r.initialEnergyJ, r.finalEnergyJ,
        std::abs(r.drivingExternalWorkJ), std::abs(r.drivenExternalWorkJ), r.frictionHeatJ}));
    REQUIRE(std::abs(r.momentumResidualNms) < 1e-7);
}

static void ClutchAnalyticCases() {
    ClutchStepInput p{1.0, 1.0, 0.0, 0.0, 100.0, 0.1};
    const auto locked = AdvanceClutch({10.0, 0.0}, p);
    CheckBalance(locked);
    REQUIRE(locked.lockedAtEnd);
    REQUIRE(Near(locked.next.drivingRadS, 5.0));
    REQUIRE(Near(locked.next.drivenRadS, 5.0));
    REQUIRE(Near(locked.frictionHeatJ, 25.0));
    REQUIRE(Near(locked.transmittedImpulseNms, 5.0));
    REQUIRE(Near(locked.slippingSeconds, 0.05));
    p.seconds = 0.01;
    const auto slipping = AdvanceClutch({10.0, 0.0}, p);
    CheckBalance(slipping);
    REQUIRE(!slipping.lockedAtEnd);
    REQUIRE(Near(slipping.next.drivingRadS, 9.0));
    REQUIRE(Near(slipping.next.drivenRadS, 1.0));
    REQUIRE(Near(slipping.frictionHeatJ, 9.0));
    p.seconds = 0.1;
    p.drivingTorqueNm = 50.0;
    p.drivenTorqueNm = -10.0;
    const auto hold = AdvanceClutch({5.0, 5.0}, p);
    CheckBalance(hold);
    REQUIRE(hold.lockedAtEnd && hold.frictionHeatJ == 0.0);
    REQUIRE(Near(hold.next.drivingRadS, 7.0));
    REQUIRE(Near(hold.transmittedImpulseNms, 3.0));
    p.drivingTorqueNm = -300.0;
    p.drivenTorqueNm = 0.0;
    const auto reverse = AdvanceClutch({10.0, 0.0}, p);
    CheckBalance(reverse);
    REQUIRE(!reverse.lockedAtEnd);
    REQUIRE(reverse.next.drivingRadS < reverse.next.drivenRadS);
    REQUIRE(Near(reverse.slippingSeconds, 0.1));
    REQUIRE(Near(reverse.frictionHeatJ, 42.0));
    p.capacityNm = 0.0;
    const auto open = AdvanceClutch({10.0, 0.0}, p);
    CheckBalance(open);
    REQUIRE(open.frictionHeatJ == 0.0 && open.transmittedImpulseNms == 0.0);
    REQUIRE(Near(open.next.drivingRadS, -20.0));
    p.capacityNm = 100.0;
    p.drivingTorqueNm = 0.0;
    const auto negative = AdvanceClutch({-10.0, 0.0}, p);
    CheckBalance(negative);
    REQUIRE(negative.lockedAtEnd);
    REQUIRE(Near(negative.transmittedImpulseNms, -5.0));
    REQUIRE(Near(negative.frictionHeatJ, locked.frictionHeatJ));
}

static void ReflectedShaftCases() {
    for (double ratio : {4.0, -4.0, 0.5}) {
        const auto r = ReflectClutchShaft(ratio, 2.0, 30.0, 100.0);
        REQUIRE(r.valid);
        REQUIRE(Near(r.inertiaKgM2 * r.speedRadS * r.speedRadS, 1800.0));
        REQUIRE(Near(r.speedRadS * r.torqueNm, 3000.0));
    }
    REQUIRE(!ReflectClutchShaft(0.0, 2.0, 30.0, 100.0).valid);
    REQUIRE(!ReflectClutchShaft(1.0, -2.0, 30.0, 100.0).valid);
    REQUIRE(!AdvanceClutch({0.0, 0.0}, {}).valid);
    ClutchStepInput p{};
    p.seconds = 0.01;
    p.capacityNm = -1.0;
    REQUIRE(!AdvanceClutch({0.0, 0.0}, p).valid);
    p.capacityNm = 10.0;
    REQUIRE(!AdvanceClutch({std::numeric_limits<double>::infinity(), 0.0}, p).valid);
    p.drivingInertiaKgM2 = 0.001;
    p.drivingTorqueNm = 100000.0;
    REQUIRE(!AdvanceClutch({0.0, 0.0}, p).valid);
}

static void ContactCases() {
    ContactSlipEnergyInput s{0.0, 0.0, 100.0, 0.3, 1000.0, 0.0, 0.01, true};
    auto r = ReviewContactSlipEnergy(s);
    REQUIRE(r.valid && r.passive);
    REQUIRE(Near(r.netDissipationJ, 300.0));
    REQUIRE(Near(r.wheelWorkJ, -300.0));
    REQUIRE(r.bodyWorkJ == 0.0);
    s.forwardMps = 30.0;
    r = ReviewContactSlipEnergy(s);
    REQUIRE(r.valid && r.netDissipationJ == 0.0);
    s.angularRadS = 0.0;
    s.longitudinalForceN = -1000.0;
    r = ReviewContactSlipEnergy(s);
    REQUIRE(r.passive && Near(r.netDissipationJ, 300.0));
    s.forwardMps = -30.0;
    s.longitudinalForceN = 1000.0;
    r = ReviewContactSlipEnergy(s);
    REQUIRE(r.passive && Near(r.netDissipationJ, 300.0));
    s.forwardMps = 10.0;
    s.angularRadS = 0.0;
    s.lateralMps = 10.0;
    s.lateralForceN = -2000.0;
    r = ReviewContactSlipEnergy(s);
    REQUIRE(r.valid && r.passive);
    REQUIRE(Near(r.returnedAxisEnergyJ, 100.0));
    REQUIRE(Near(r.positiveAxisDissipationJ, 200.0));
    REQUIRE(Near(r.netDissipationJ, 100.0));
    REQUIRE(Near(r.balanceResidualJ, 0.0));
    s.lateralForceN = 0.0;
    r = ReviewContactSlipEnergy(s);
    REQUIRE(r.valid && !r.passive && Near(r.netDissipationJ, -100.0));
    s.contact = false;
    REQUIRE(!ReviewContactSlipEnergy(s).valid);
    s.contact = true;
    s.radiusM = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(!ReviewContactSlipEnergy(s).valid);
    ContactEnergySum total;
    REQUIRE(total.Add(1e16));
    REQUIRE(total.Add(1.0));
    REQUIRE(total.Add(-1e16));
    REQUIRE(total.Value() == 1.0);
    REQUIRE(!total.Add(std::numeric_limits<double>::infinity()));
    REQUIRE(total.Value() == 1.0);
}

static void WheelHistoryCases() {
    WheelSpeedLimits limits{};
    limits.maximumWheelAccelerationMps2 = 100.0;
    limits.maximumTrustedGapSeconds = 0.10;
    WheelSpeedSample s{};
    s.frameSeconds = 0.02;
    s.vehicleSpeedMps = 20.0;
    s.rollingRadiusMeters.fill(0.25);
    s.angularSpeedRadPerSecond.fill(80.0);
    s.inContact.fill(true);
    const auto initial = ReviewWheelSpeedSample(s, limits, {});
    REQUIRE(initial.valid && initial.plausible[0]);
    s.angularSpeedRadPerSecond[0] = 160.0;
    auto spike = ReviewWheelSpeedSample(s, limits, initial.next);
    REQUIRE(spike.valid && !spike.plausible[0] && spike.plausible[1]);
    REQUIRE(Near(spike.next.untrustedSeconds[0], 0.02));
    REQUIRE(spike.next.surfaceSpeedMps[0] == 20.0);
    s.angularSpeedRadPerSecond[0] = 92.0;
    const auto recovery = ReviewWheelSpeedSample(s, limits, spike.next);
    // 3 m/s over 40 ms is plausible; comparing to the old speed over 20 ms is not.
    REQUIRE(recovery.valid && recovery.plausible[0]);
    REQUIRE(recovery.next.untrustedSeconds[0] == 0.0);
    REQUIRE(Near(recovery.next.surfaceSpeedMps[0], 23.0));
    s.angularSpeedRadPerSecond[0] = 160.0;
    auto history = recovery.next;
    for (int i = 0; i < 7; ++i) {
        spike = ReviewWheelSpeedSample(s, limits, history);
        REQUIRE(spike.valid && !spike.plausible[0] && spike.plausible[1]);
        history = spike.next;
    }
    REQUIRE(history.gapExpired[0]);
    REQUIRE(history.untrustedSeconds[0] <= limits.maximumTrustedGapSeconds);
    s.angularSpeedRadPerSecond[0] = 92.0;
    auto stillExpired = ReviewWheelSpeedSample(s, limits, history);
    REQUIRE(stillExpired.valid && !stillExpired.plausible[0]);
    s.inContact[0] = false;
    auto airborne = ReviewWheelSpeedSample(s, limits, stillExpired.next);
    REQUIRE(airborne.valid && !airborne.plausible[0]);
    REQUIRE(!airborne.next.gapExpired[0]);
    s.inContact[0] = true;
    s.angularSpeedRadPerSecond[0] = 160.0;
    auto landed = ReviewWheelSpeedSample(s, limits, airborne.next);
    REQUIRE(landed.valid && landed.plausible[0]);
    auto corrupt = landed.next;
    corrupt.untrustedSeconds[0] = std::numeric_limits<double>::quiet_NaN();
    REQUIRE(!ReviewWheelSpeedSample(s, limits, corrupt).valid);
    corrupt = landed.next;
    corrupt.surfaceSpeedMps[0] = 200.0;
    REQUIRE(!ReviewWheelSpeedSample(s, limits, corrupt).valid);
    limits.maximumTrustedGapSeconds = 0.01;
    REQUIRE(!ReviewWheelSpeedSample(s, limits, landed.next).valid);
}

static void RandomizedCases() {
    std::mt19937_64 rng(0x4c6174654272616bULL);
    const auto uniform = [&](double lo, double hi) {
        return lo + (hi - lo) * static_cast<double>(rng() >> 11) / 9007199254740992.0;
    };
    for (int i = 0; i < 20000; ++i) {
        ClutchShaftState s{uniform(-250.0, 250.0), uniform(-250.0, 250.0)};
        ClutchStepInput p{uniform(0.1, 4.0), uniform(0.1, 4.0), uniform(-300.0, 300.0),
            uniform(-300.0, 300.0), uniform(0.0, 500.0), uniform(0.0001, 0.1)};
        const auto whole = AdvanceClutch(s, p);
        CheckBalance(whole);
        const auto identical = AdvanceClutch(s, p);
        REQUIRE(identical.next.drivingRadS == whole.next.drivingRadS);
        REQUIRE(identical.frictionHeatJ == whole.frictionHeatJ);
        p.seconds *= 0.5;
        const auto half = AdvanceClutch(s, p);
        const auto second = AdvanceClutch(half.next, p);
        CheckBalance(half);
        CheckBalance(second);
        REQUIRE(Near(whole.next.drivingRadS, second.next.drivingRadS));
        REQUIRE(Near(whole.next.drivenRadS, second.next.drivenRadS));
        REQUIRE(Near(whole.frictionHeatJ, half.frictionHeatJ + second.frictionHeatJ));
        REQUIRE(Near(whole.transmittedImpulseNms, half.transmittedImpulseNms + second.transmittedImpulseNms));
        ContactSlipEnergyInput c{uniform(-100.0, 100.0), uniform(-100.0, 100.0),
            uniform(-300.0, 300.0), uniform(0.2, 0.5), uniform(-10000.0, 10000.0),
            uniform(-10000.0, 10000.0), p.seconds, true};
        const auto e = ReviewContactSlipEnergy(c);
        REQUIRE(e.valid);
        REQUIRE(std::abs(e.balanceResidualJ) < 1e-8);
        REQUIRE(Near(e.netDissipationJ, e.positiveAxisDissipationJ - e.returnedAxisEnergyJ));
    }
}

static void LongRunAndTiming() {
    constexpr int count = 300000;
    ClutchShaftState state{50.0, 0.0};
    ClutchStepInput p{0.5, 1.5, 30.0, -30.0, 25.0, 0.001};
    ContactEnergySum heat;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < count; ++i) {
        // Net torque is zero, and alternating torque demand exercises stick/slip.
        p.drivingTorqueNm = i % 2000 < 1000 ? 30.0 : -30.0;
        p.drivenTorqueNm = -p.drivingTorqueNm;
        const auto r = AdvanceClutch(state, p);
        CheckBalance(r);
        REQUIRE(heat.Add(r.frictionHeatJ));
        state = r.next;
    }
    const auto end = std::chrono::steady_clock::now();
    REQUIRE(Near(0.5 * state.drivingRadS + 1.5 * state.drivenRadS, 25.0, 1e-8));
    REQUIRE(heat.Value() > 0.0);
    const double ms = std::chrono::duration<double, std::milli>(end - start).count();
    std::printf("%d clutch steps (%.0f simulated seconds): %.3f ms, heat %.3f J\n", count, count * p.seconds, ms, heat.Value());
}

int main() {
    ClutchAnalyticCases();
    ReflectedShaftCases();
    ContactCases();
    WheelHistoryCases();
    RandomizedCases();
    LongRunAndTiming();
    std::puts("All clutch/contact-energy research checks passed.");
}
