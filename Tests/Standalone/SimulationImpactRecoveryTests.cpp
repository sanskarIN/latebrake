#include "Vehicles/SimulationImpactRecovery.h"
#include "Vehicles/SimulationPitService.h"
#include "Vehicles/SimulationSpeedAuthority.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace latebrake;

namespace
{
constexpr ArcadeImpactSample Strong{1'155'000., 1100., 1800., 0., true};
constexpr double Step = .04;

void Verify(bool good, const char* why)
{
    if (!good)
    {
        std::cerr << why << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double a, double b)
{
    return std::abs(a - b) < 1.e-8;
}

SimulationImpactRecoverySample Scene()
{
    SimulationImpactRecoverySample f;
    f.Contact.PhysicsReady = true;
    f.Contact.DeltaSeconds = Step;
    f.Contact.Probes.fill({true, 65., 1.});
    f.ContactEpoch = 6;
    f.RequestedThrottle = .9;
    return f;
}

void QualifiedImpactAndPedalHandback()
{
    SimulationImpactRecovery p;
    auto f = Scene();
    auto weak = Strong;
    weak.NormalImpulseKgCmPerSecond -= 1100.;
    Verify(!p.ObserveImpact(weak) && p.Advance(f).AllowsPropulsion,
        "subthreshold real impact may wear the car but cannot latch this control");
    Verify(p.ObserveImpact(Strong) && !p.ObserveImpact(Strong), "duplicate accepted callback has no authority");
    const auto seed = p.Advance(f);
    Verify(!seed.AllowsPropulsion && seed.LiveHoldSeconds == 0. &&
        seed.Phase == SimulationImpactRecoveryPhase::ImpactHold, "initial endpoint creates no measured time");
    for (int i=1; i<=4; ++i)
    {
        const auto hold = p.Advance(f);
        Verify(!hold.AllowsPropulsion && Near(hold.LiveHoldSeconds, i*Step) && hold.SettledSeconds == 0.,
            "minimum hold uses coherent endpoint pairs without borrowing settling time");
    }
    for (int i=1; i<=5; ++i)
    {
        const auto settle = p.Advance(f);
        Verify(!settle.AllowsPropulsion && Near(settle.SettledSeconds, std::min(.18, i*Step)),
            "actual front and rear support earns independent settled intervals");
    }
    for (int i=0; i<12; ++i)
    {
        const auto held = p.Advance(f);
        Verify(held.Phase == SimulationImpactRecoveryPhase::AwaitingNeutral &&
            !held.AllowsPropulsion && held.NeutralSeconds == 0., "held raw pedal cannot authorize power");
    }
    f.RequestedThrottle = 0.;
    Verify(p.Advance(f).NeutralSeconds == 0., "first neutral endpoint is not an interval");
    Verify(Near(p.Advance(f).NeutralSeconds, .04), "two neutral endpoints earn first interval");
    const auto released = p.Advance(f);
    Verify(!released.AllowsPropulsion && !p.IsPending() &&
        released.Phase == SimulationImpactRecoveryPhase::HandbackConfirmed,
        "last confirming endpoint never reapplies motor in its elapsed frame");
    Verify(p.Advance(f).AllowsPropulsion, "subsequent frame may recouple through original drivetrain");
    Verify(p.ObserveImpact(Strong), "different qualified impact after cooldown can latch again");
}

void InterruptedEvidenceAndExistingAuthorities()
{
    SimulationImpactRecovery p;
    auto f = Scene();
    Verify(p.ObserveImpact(Strong), "physical hit accepted");
    for (int i=0; i<12; ++i) p.Advance(f);
    f.RequestedThrottle = 0.;
    p.Advance(f);
    Verify(p.Advance(f).NeutralSeconds > 0., "established same-epoch raw pedal evidence");
    ++f.ContactEpoch;
    f.Contact.Probes[2] = {};
    f.Contact.Probes[3] = {};
    const auto interrupted = p.Advance(f);
    Verify(!interrupted.AllowsPropulsion && interrupted.SettledSeconds == 0. && interrupted.NeutralSeconds == 0.,
        "teleport and two front-only hits discard settling and pedal but do not clear pending impact");
    p.Suspend();
    f = Scene();
    f.YawRadiansPerSecond = 1.1;
    for (int i=0; i<8; ++i)
    {
        const auto spinning = p.Advance(f);
        Verify(!spinning.AllowsPropulsion && spinning.SettledSeconds == 0.,
            "supported but spinning chassis does not qualify");
    }

    SimulationSpeedAuthority speed;
    const SimulationSpeedSample limit{f.Contact, f.ContactEpoch, 6500., 0., 1., 0.,
        1100., 6000., 1., 0., true};
    const auto limited = speed.Advance(limit);
    Verify(limited.Valid && limited.Phase == SimulationSpeedPhase::BrakePriority &&
        limited.ForceX == 0. && p.IsPending(), "existing service/opposite braking outranks the supplemental governor");
    SimulationPitService pit;
    const PitServiceObservation visit{Step, RacePitBay.X, RacePitBay.Y, 0., 0.,
        true, false, true, true, true, true, true};
    Verify(!pit.Advance(visit, f.Contact, f.ContactEpoch, true).ParkedInterval &&
        pit.Advance(visit, f.Contact, f.ContactEpoch, true).ParkedInterval && p.IsPending(),
        "ordinary pit observation can accumulate independently but cannot erase an impact");
    p.Reset();
    Verify(!p.IsPending() && p.Advance(f).AllowsPropulsion, "new race reset clears private impact state");
}
}

int main()
{
    QualifiedImpactAndPedalHandback();
    InterruptedEvidenceAndExistingAuthorities();
}
