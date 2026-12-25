#include "AI/RivalPitMergeCourtesy.h"
#include "Racing/RacePitService.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr PilotCommand Route{0.76, -0.24, false, false};
constexpr double Step = 0.05;

void Check(bool good, const char* message)
{
    if (good) return;
    std::cerr << "RivalPitMergeCourtesy FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

RivalLocalHeadwaySample OnSouth(double rivalSide = 0.0,
    double playerOffsetFromBay = 0.0)
{
    return {0, {{-1020.0, SouthY + rivalSide}, 0.0},
        {{RacePitBay.X, RacePitBay.Y + playerOffsetFromBay}, 0.0},
        {1700.0, 0.0}, {}, Step, 600.0, 5, 1, true, true, false};
}

void Advance(RivalLocalHeadwaySample& s,
    CircuitPoint nextPlayerVelocity = {}) noexcept
{
    s.Rival.Position.X += s.RivalVelocity.X * Step;
    s.Rival.Position.Y += s.RivalVelocity.Y * Step;
    s.Leader.Position.X +=
        0.5 * Step * (s.LeaderVelocity.X + nextPlayerVelocity.X);
    s.Leader.Position.Y +=
        0.5 * Step * (s.LeaderVelocity.Y + nextPlayerVelocity.Y);
    s.LeaderVelocity = nextPlayerVelocity;
    ++s.Sequence;
}

void ArmWithParkedPlayer(RivalPitMergeCourtesy& courtesy, RivalLocalHeadwaySample& sample)
{
    for (int frame = 0; frame < 3; ++frame)
    {
        const auto observed = courtesy.Apply(Route, sample);
        Check(observed.Status == PitMergeStatus::ObservingBay &&
              Same(observed.Command, Route) && observed.ExitEvidenceSeconds == 0.0,
              "seed plus less than 0.15 seconds parked is observation only");
        Advance(sample);
    }
    const auto armed = courtesy.Apply(Route, sample);
    Check(armed.Status == PitMergeStatus::WatchingExit && Same(armed.Command, Route) &&
          std::abs(armed.ObservedBaySeconds - 0.15) < 1.0e-9 &&
          std::abs(armed.ExitEvidenceSeconds - 1.20) < 1.0e-9,
          "consecutive physical pit residence enables watching but parked traffic never clamps");
}

void SimultaneousMergeNotMerelyBayPresence()
{
    RivalPitMergeCourtesy courtesy;
    auto inner = OnSouth();
    ArmWithParkedPlayer(courtesy, inner);
    Advance(inner, {150.0, -270.0});
    const auto actualMerge = courtesy.Apply(Route, inner);
    Check(actualMerge.Status == PitMergeStatus::Yielding &&
          actualMerge.FirstOverlapSeconds >= 0.0 &&
          actualMerge.FirstOverlapSeconds <= 0.90 &&
          actualMerge.Command.Throttle == actualMerge.ThrottleCeiling &&
          actualMerge.Command.Throttle < Route.Throttle &&
          actualMerge.Command.Steering == Route.Steering &&
          !actualMerge.Command.Brake && !actualMerge.Command.Arrived,
          "actual bay egress only caps throttle while both footprint time intervals overlap");

    courtesy.Reset();
    auto outer = OnSouth(-240.0);
    ArmWithParkedPlayer(courtesy, outer);
    Advance(outer, {150.0, -270.0});
    const auto separated = courtesy.Apply(Route, outer);
    Check(separated.Status == PitMergeStatus::WatchingExit &&
          Same(separated.Command, Route) && separated.FirstOverlapSeconds < 0.0,
          "same physical bay, but separate rival line on the actual broad road needs no courtesy");

    courtesy.Reset();
    auto away = OnSouth();
    ArmWithParkedPlayer(courtesy, away);
    Advance(away, {150.0, 200.0});
    Check(Same(courtesy.Apply(Route, away).Command, Route),
          "player moving farther into pit shoulder never yields the rival");

    courtesy.Reset();
    auto far = OnSouth();
    far.Rival.Position.X -= 1650.0;
    ArmWithParkedPlayer(courtesy, far);
    Advance(far, {150.0, -270.0});
    Check(Same(courtesy.Apply(Route, far).Command, Route),
          "longitudinal timing excludes a lateral move before the rival reaches it");
}

void RemeasuredEgressAndExpiry()
{
    RivalPitMergeCourtesy courtesy;
    auto sample = OnSouth(0.0, -230.0);
    ArmWithParkedPlayer(courtesy, sample);
    Advance(sample, {150.0, -320.0});
    courtesy.Apply(Route, sample);
    Advance(sample, {150.0, -320.0});
    courtesy.Apply(Route, sample);
    Advance(sample, {150.0, -320.0});
    Check(!IsInRacePitBay(sample.Leader.Position.X, sample.Leader.Position.Y),
          "test moves actual measured player beyond authored bay");
    auto egress = courtesy.Apply(Route, sample);
    Check(egress.Status == PitMergeStatus::Yielding &&
          egress.ObservedBaySeconds == 0.0 && egress.ExitEvidenceSeconds > 1.0 &&
          egress.ExitEvidenceSeconds < 1.20,
          "brief egress inherits earlier confirmed residence, not permanent bay status");
    for (int frame = 0; frame < 25; ++frame)
    {
        Advance(sample, {150.0, 0.0});
        egress = courtesy.Apply(Route, sample);
    }
    Check(egress.ExitEvidenceSeconds == 0.0 && Same(egress.Command, Route),
          "the finite evidence lease expires even for the same still-live actor");
}

void FailOpenAndUnchangedAuthority()
{
    RivalPitMergeCourtesy courtesy;
    auto sample = OnSouth();
    ArmWithParkedPlayer(courtesy, sample);
    Advance(sample, {150.0, -270.0});
    Check(courtesy.Apply(Route, sample).Status == PitMergeStatus::Yielding,
          "stale controls begin with live merge evidence");
    const auto stale = courtesy.Apply(Route, sample);
    Check(stale.Status == PitMergeStatus::Unavailable && Same(stale.Command, Route),
          "duplicate tick releases only this optional layer");
    --sample.Sequence;
    Check(courtesy.Apply(Route, sample).Status == PitMergeStatus::Unavailable,
          "regressing sequence cannot recreate a bay observation");

    courtesy.Reset();
    sample = OnSouth();
    ArmWithParkedPlayer(courtesy, sample);
    Advance(sample, {150.0, -270.0});
    sample.Leader.Position.Y -= 160.0;
    const auto jump = courtesy.Apply(Route, sample);
    Check(Same(jump.Command, Route) && jump.ExitEvidenceSeconds == 0.0,
          "same actor teleport does not masquerade as observed egress");
    sample.ActorKey = 23;
    ++sample.Sequence;
    Check(courtesy.Apply(Route, sample).ExitEvidenceSeconds == 0.0,
          "replacement actor cannot reuse the previous pit lease");
    sample.ActorKey = 0;
    ++sample.Sequence;
    Check(courtesy.Apply(Route, sample).Status == PitMergeStatus::Unavailable,
          "removed actor cannot leave a stored throttle cap");

    courtesy.Reset();
    sample = OnSouth();
    ArmWithParkedPlayer(courtesy, sample);
    Advance(sample, {150.0, -270.0});
    auto brake = Route;
    brake.Throttle = 0.0;
    brake.Brake = true;
    Check(Same(courtesy.Apply(brake, sample).Command, brake),
          "courtesy cannot replace downstream braking or steering");
    Advance(sample, {150.0, -270.0});
    sample.Simulation = false;
    const auto arcade = courtesy.Apply(Route, sample);
    Check(arcade.Status == PitMergeStatus::Legacy && Same(arcade.Command, Route),
          "Arcade original command is exactly unchanged");

    sample.Simulation = true;
    sample.NextGate = 2;
    sample.Rival = {{1100.0, NorthY}, 180.0};
    sample.Leader = {{600.0, NorthY}, 180.0};
    sample.RivalVelocity = {-1700.0, 0.0};
    sample.LeaderVelocity = {-100.0, 0.0};
    const auto north = courtesy.Apply(Route, sample);
    Check(north.Status == PitMergeStatus::OtherCorridor && Same(north.Command, Route),
          "the genuinely different north straight has no authored service bay");
}
} // namespace

int main()
{
    SimultaneousMergeNotMerelyBayPresence();
    RemeasuredEgressAndExpiry();
    FailOpenAndUnchangedAuthority();
    std::cout << "Authored pit egress, simultaneous conflicts and stale controls passed.\n";
    return EXIT_SUCCESS;
}
