#include "AI/RivalOpponentEpoch.h"
#include "AI/RivalRouteProgress.h"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool good, const char* detail)
{
    if (good) return;
    std::cerr << "RivalOpponentEpoch FAIL: " << detail << '\n';
    std::exit(EXIT_FAILURE);
}

OpponentEpochSample Player(std::uint64_t frame, std::uint64_t revision = 4)
{
    return {17, revision, frame, 0.10, true, true};
}

void PhysicalPlacementAndReplacementRequireNewIntervals()
{
    RivalOpponentEpoch state;
    const auto seed = state.Observe(Player(1));
    Check(seed.Status == OpponentEpochStatus::Acquiring &&
          seed.ResetTrafficMemory && !seed.AllowOptionalTraffic &&
          seed.ObservedFrames == 1 && seed.ObservedSeconds == 0.0,
          "first fresh observation seeds but cannot create an interval");
    const auto shortWindow = state.Observe(Player(2));
    Check(!shortWindow.ResetTrafficMemory && !shortWindow.AllowOptionalTraffic &&
          shortWindow.ObservedFrames == 2 && shortWindow.ObservedSeconds == 0.10,
          "a fresh pair under the measured duration is still acquiring");
    const auto ready = state.Observe(Player(3));
    Check(ready.Status == OpponentEpochStatus::Ready && ready.AllowOptionalTraffic &&
          !ready.ResetTrafficMemory && ready.ObservedFrames == 3,
          "only sufficient fresh qualified intervals permit optional traffic behavior");

    // The GameMode revision is deliberately not an input here: same token,
    // different actual pawn placement revision must rebase immediately.
    const auto sameDriverMoved = state.Observe(Player(4, 5));
    Check(sameDriverMoved.Status == OpponentEpochStatus::PlacementChanged &&
          sameDriverMoved.ResetTrafficMemory && !sameDriverMoved.AllowOptionalTraffic &&
          sameDriverMoved.ObservedFrames == 1 && sameDriverMoved.ObservedSeconds == 0.0,
          "paid or failed placement invalidates old opponent history even with same pawn");
    Check(!state.Observe(Player(5, 5)).AllowOptionalTraffic &&
          state.Observe(Player(6, 5)).AllowOptionalTraffic,
          "continuing valid post-placement observations requalify independently");

    auto replacement = Player(7, 5);
    replacement.Actor = 18;
    const auto swapped = state.Observe(replacement);
    Check(swapped.Status == OpponentEpochStatus::ActorChanged &&
          swapped.ResetTrafficMemory && !swapped.AllowOptionalTraffic,
          "a different actual driver cannot inherit old tactical evidence");
}

void StaleFramesUnknownDataAndArcade()
{
    RivalOpponentEpoch state;
    state.Observe(Player(1));
    state.Observe(Player(2));
    Check(state.Observe(Player(3)).AllowOptionalTraffic, "stale setup qualified");
    const auto duplicate = state.Observe(Player(3));
    Check(duplicate.Status == OpponentEpochStatus::StaleFrame &&
          duplicate.ResetTrafficMemory && !duplicate.AllowOptionalTraffic,
          "duplicate physics frame removes optional history");
    Check(state.Observe(Player(2)).Status == OpponentEpochStatus::StaleFrame,
          "regressing frame cannot re-seed");
    Check(!state.Observe(Player(4)).AllowOptionalTraffic,
          "fresh sequence starts again after discontinuity");

    auto unavailable = Player(5);
    unavailable.FrameSeconds = std::numeric_limits<double>::quiet_NaN();
    Check(state.Observe(unavailable).Status == OpponentEpochStatus::Unavailable,
          "invalid frame cannot contribute dwell");
    unavailable = Player(6);
    unavailable.PlayerReady = false;
    Check(state.Observe(unavailable).Status == OpponentEpochStatus::Unavailable,
          "loss of qualified local player drops traffic memory");
    Check(!state.Observe(Player(7)).AllowOptionalTraffic,
          "returning player must be measured again");

    auto arcade = Player(0);
    arcade.Simulation = false;
    arcade.PlayerReady = false;
    const auto bypass = state.Observe(arcade);
    Check(bypass.Status == OpponentEpochStatus::Legacy &&
          bypass.AllowOptionalTraffic && !bypass.ResetTrafficMemory,
          "Arcade bypass does not author any extra tactical reset or throttle gate");
    Check(!state.Observe(Player(1)).AllowOptionalTraffic,
          "returning to Simulation cannot inherit legacy history");
    state.Reset();
    Check(state.Observe(Player(1)).Status == OpponentEpochStatus::Acquiring,
          "explicit restart/session reset clears only the local continuity pin");
}

void PreserveVerifiedGateAndAttemptAccounting()
{
    RivalOpponentEpoch state;
    RivalRouteProgress route;
    for (std::uint64_t frame = 1; frame <= 81; ++frame)
    {
        const auto continuity = state.Observe(Player(frame));
        const auto observed = route.ObserveVerifiedGate(
            8000.0, 0.0, 0.10, false, !continuity.AllowOptionalTraffic);
        Check(!observed.NeedsRecovery, "old opponent setup reaches only 7.9 seconds of stall");
    }
    Check(route.MayRequestRecoveryOnNextFrame(0.10), "pre-placement rival stall is imminent");
    const auto continuity = state.Observe(Player(82, 5));
    Check(continuity.ResetTrafficMemory && !continuity.AllowOptionalTraffic,
          "the exact already-observed player placement resets pending stall evidence");
    const auto blocked = route.ObserveVerifiedGate(
        8000.0, 0.0, 0.10, false, !continuity.AllowOptionalTraffic);
    Check(!blocked.NeedsRecovery && route.GetRecoveryCount() == 0 &&
          !route.HasPendingRecovery() && !route.MayRequestRecoveryOnNextFrame(0.10),
          "opponent placement cannot produce an immediate stale recovery");

    const auto realGate = route.ObserveVerifiedGate(
        50.0, 900.0, 0.10, true, !continuity.AllowOptionalTraffic);
    Check(realGate.Advanced && route.GetNextWaypoint() == 1 &&
          route.GetRecoveryCount() == 0,
          "an independently verified rival crossing still counts during traffic quarantine");

    for (std::uint64_t frame = 83; frame < 163; ++frame)
    {
        const auto traffic = state.Observe(Player(frame, 5));
        const auto next = route.ObserveVerifiedGate(
            8000.0, 0.0, 0.10, false, !traffic.AllowOptionalTraffic);
        Check(!next.NeedsRecovery, "reacquired player needs a wholly new stall window");
    }
    const auto traffic = state.Observe(Player(163, 5));
    const auto genuine = route.ObserveVerifiedGate(
        8000.0, 0.0, 0.10, false, !traffic.AllowOptionalTraffic);
    Check(genuine.NeedsRecovery && route.GetRecoveryCount() == 1 &&
          route.ReportRecoveryResult(true) && route.GetSuccessfulRecoveryCount() == 1 &&
          route.GetNextWaypoint() == 1,
          "a genuine fresh confirmed stall still generates one auditable recovery");
}
} // namespace

int main()
{
    PhysicalPlacementAndReplacementRequireNewIntervals();
    StaleFramesUnknownDataAndArcade();
    PreserveVerifiedGateAndAttemptAccounting();
    std::cout << "Rival opponent continuity epochs passed.\n";
    return EXIT_SUCCESS;
}
