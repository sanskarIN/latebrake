#include "AI/RivalVerifiedTurnHandoff.h"
#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>

namespace
{
using namespace latebrake;

constexpr double Frame = 0.05;

void Check(bool ok, const char* detail)
{
    if (ok) return;
    std::cerr << "RivalVerifiedTurnHandoff FAIL: " << detail << '\n';
    std::exit(EXIT_FAILURE);
}

RivalTurnHandoffSample FirstPhysicalSample(int crossed)
{
    const auto incoming = DescribeFleetIncomingStraight(crossed);
    const int next = (crossed + 1) % CircuitGateCount;
    const auto other = CircuitGate((crossed + 2) % CircuitGateCount);
    const auto gate = CircuitGate(crossed);
    return {next,
        {{gate.X + incoming.Forward.X * 40.0,
          gate.Y + incoming.Forward.Y * 40.0}, incoming.Heading},
        {other, 0.0},
        {incoming.Forward.X * 700.0, incoming.Forward.Y * 700.0}, {}, Frame,
        3, true, true, true};
}

void StepHeading(RivalTurnHandoffSample& sample, double nextHeading)
{
    const double phi = nextHeading * std::numbers::pi / 180.0;
    const CircuitPoint newVelocity{700.0 * std::cos(phi), 700.0 * std::sin(phi)};
    sample.Rival.Position.X +=
        Frame * 0.5 * (sample.RivalVelocity.X + newVelocity.X);
    sample.Rival.Position.Y +=
        Frame * 0.5 * (sample.RivalVelocity.Y + newVelocity.Y);
    sample.Rival.HeadingDegrees = nextHeading;
    sample.RivalVelocity = newVelocity;
}

void ExactGeometryAndMeasuredHandoff()
{
    for (int crossed = 0; crossed < CircuitGateCount; ++crossed)
    {
        RivalVerifiedTurnHandoff behavior;
        auto sample = FirstPhysicalSample(crossed);
        const auto incoming = DescribeFleetIncomingStraight(crossed);
        const auto outgoing = DescribeFleetIncomingStraight(sample.NextGate);
        const double exitHeading = incoming.Heading + 90.0;
        Check(behavior.Observe(sample).Status == TurnHandoffStatus::Inactive,
              "mere proximity to a real corner cannot arm the policy");
        behavior.OnVerifiedGate(crossed, (sample.NextGate + 1) % CircuitGateCount);
        Check(behavior.Observe(sample).Status == TurnHandoffStatus::Inactive,
              "non-successor route cannot create a handoff");
        behavior.OnVerifiedGate(crossed, sample.NextGate);
        Check(behavior.Observe(sample).Status == TurnHandoffStatus::Observing,
              "first physical sample contributes no earned guidance interval");
        StepHeading(sample, incoming.Heading);
        auto guided = behavior.Observe(sample);
        Check(guided.UsesAim() && guided.OwnsTransition() &&
              guided.ThrottleCeiling < 0.60 &&
              FleetLanePoseFitsSlab({guided.Aim, outgoing.Heading}, outgoing.Slab) &&
              FleetLanePoseFitsSlab({guided.Aim, incoming.Heading}, incoming.Slab),
              "each authored corner gets a bounded aim confined to both real slabs");
        for (int i = 1; i <= 6; ++i)
        {
            StepHeading(sample, incoming.Heading + i * 15.0);
            guided = behavior.Observe(sample);
            Check(guided.OwnsTransition() && guided.ThrottleCeiling <= 0.52,
                  "contiguous physical turn retains local guidance without releasing pace early");
        }
        bool released = false;
        for (int i = 0; i < 9 && !released; ++i)
        {
            StepHeading(sample, exitHeading);
            guided = behavior.Observe(sample);
            released = guided.Status == TurnHandoffStatus::Released;
            if (!released)
                Check(guided.OwnsTransition(), "not enough measured exit evidence yet");
        }
        Check(released && !guided.UsesAim() &&
              guided.OutgoingProgressCm >= RivalVerifiedTurnHandoff::MinimumExitProgressCm &&
              guided.ExitEvidenceSeconds >= RivalVerifiedTurnHandoff::ExitConfirmSeconds - 1e-9 &&
              guided.ThrottleCeiling == 1.0,
              "only aligned, physically measured exit progress releases handoff pace");
        Check(behavior.Observe(sample).Status == TurnHandoffStatus::Inactive,
              "one handoff does not restart itself on the same gate");
    }
}

void UnsupportedGeometryTrafficAndFrameAge()
{
    RivalVerifiedTurnHandoff behavior;
    auto sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.Rival.Position.X += 750.0;
    Check(behavior.Observe(sample).Status == TurnHandoffStatus::Unavailable,
          "an asphalt center outside the padded common overlap is unsupported");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.AcceptedGroundProbes = 1;
    Check(behavior.Observe(sample).Status == TurnHandoffStatus::Unavailable,
          "airborne/one-probe state cannot authorize the transition");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.Player = {{EastX, SouthY + 325.0}, 90.0};
    behavior.Observe(sample);
    StepHeading(sample, 0.0);
    const auto nearPlayer = behavior.Observe(sample);
    Check(nearPlayer.Status == TurnHandoffStatus::TrafficBlocked &&
          !nearPlayer.UsesAim() && nearPlayer.ThrottleCeiling == 1.0,
          "a real player envelope in the proposed corridor keeps existing traffic authority");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    behavior.Observe(sample);
    sample.Rival.Position.X += 190.0;
    Check(behavior.Observe(sample).Status == TurnHandoffStatus::Unavailable,
          "a jump within the common asphalt is not a measured turn trajectory");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.FrameSeconds = 0.25;
    Check(behavior.Observe(sample).Status == TurnHandoffStatus::Unavailable,
          "renderer hitch cannot become a long accepted corner transition sample");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.RivalVelocity = {};
    auto expired = behavior.Observe(sample);
    for (int i = 0; i < 30 && expired.Status != TurnHandoffStatus::Expired; ++i)
        expired = behavior.Observe(sample);
    Check(expired.Status == TurnHandoffStatus::Expired && !expired.UsesAim(),
          "stalled verified-turn guidance cannot exist indefinitely");

    sample = FirstPhysicalSample(0);
    behavior.OnVerifiedGate(0, 1);
    sample.Simulation = false;
    const auto arcade = behavior.Observe(sample);
    Check(arcade.Status == TurnHandoffStatus::Legacy && !arcade.UsesAim() &&
          arcade.ThrottleCeiling == 1.0,
          "Arcade keeps existing aim and longitudinal commands exactly");
}

void AuthoritativeRouteIsIndependent()
{
    RivalRouteProgress route(4, 1);
    RivalVerifiedTurnHandoff behavior;
    // No proxy event from a target, touch or pose decision may award a gate.
    auto sample = FirstPhysicalSample(0);
    behavior.Observe(sample);
    Check(route.GetNextWaypoint() == 0, "portable turn logic has no checkpoint permission");
    const auto actual = route.ObserveVerifiedGate(50.0, 700.0, Frame, true);
    Check(actual.Advanced && route.GetNextWaypoint() == 1,
          "the existing independently verified physical gate still owns progression");
    behavior.OnVerifiedGate(0, route.GetNextWaypoint());
    sample.TrafficObservationReady = false;
    Check(behavior.Observe(sample).Status == TurnHandoffStatus::Unavailable &&
          route.GetNextWaypoint() == 1 && route.GetRecoveryCount() == 0,
          "unavailable optional transition cannot undo gate credit or demand recovery");
}
} // namespace

int main()
{
    ExactGeometryAndMeasuredHandoff();
    UnsupportedGeometryTrafficAndFrameAge();
    AuthoritativeRouteIsIndependent();
    std::cout << "Verified authored-junction handoff passed.\n";
    return EXIT_SUCCESS;
}
