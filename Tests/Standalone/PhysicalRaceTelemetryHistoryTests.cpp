#include "PhysicalRaceTelemetryTestFixtures.h"
#include <array>
#include <cmath>
#include <iostream>
#include <utility>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void ConfigureAndReset()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "history configures with strict telemetry settings");
    Require(history.Empty() && history.Size() == 0 &&
            history.Accepted() == 0 && history.Rejected() == 0,
            "new history starts empty");
    auto invalid = TelemetrySettings{};
    invalid.MaximumFrameSeconds = 0.0;
    Require(!history.Configure(invalid),
            "history rejects invalid telemetry settings");
    Require(history.Configure({}),
            "history can be reconfigured after invalid attempt");
    Require(history.Append(MakeFrame()) == HistoryFault::None,
            "history accepts first source frame");
    history.Reset();
    Require(history.Empty() && history.Accepted() == 0 &&
            history.Rejected() == 0 && history.Fault() == HistoryFault::None,
            "history reset clears frames and counters");
}

static void AppendFaults()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}), "append fault history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "first frame accepted");
    Require(history.Append(frame) == HistoryFault::StaleFrame,
            "duplicate frame is rejected as stale");
    Require(history.Rejected() == 1,
            "stale frame increments rejection count");
    auto missing = frame;
    Advance(missing);
    Advance(missing);
    Require(history.Append(missing) == HistoryFault::MissingFrame,
            "missing intermediate engine frame is rejected");
    auto clock = frame;
    Advance(clock);
    clock.PhysicsClockSeconds += 0.5;
    Require(history.Append(clock) == HistoryFault::ClockMismatch,
            "source clock discontinuity is rejected");
    auto discontinuity = frame;
    Advance(discontinuity);
    discontinuity.Cars[2].PositionCm.X += 4000.0;
    discontinuity.Cars[2].TrackDistanceCm += 4000.0;
    Require(history.Append(discontinuity) == HistoryFault::DiscontinuousPhysics,
            "teleported chassis frame is rejected");
    auto roster = frame;
    Advance(roster);
    ChangeRoster(roster, 4);
    Require(history.Append(roster) == HistoryFault::LostRoster,
            "changed actor roster invalidates history epoch");
    Require(history.Size() == 0 && history.RosterResetCount() == 1,
            "roster change clears stale history");
    auto newEpoch = MakeFrame(500, 50.0);
    ChangeSession(newEpoch, 7);
    Require(history.Append(newEpoch) == HistoryFault::None,
            "new session can begin clean history after reset");
}

static void BoundedRingBuffer()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}), "ring buffer history configures");
    auto frame = MakeFrame(1000, 100.0);
    Require(history.Append(frame) == HistoryFault::None,
            "ring buffer first frame accepted");
    const int total = static_cast<int>(TelemetryHistoryCapacity) + 80;
    for (int index = 1; index < total; ++index)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "ring buffer accepts continuous source frame");
    }
    Require(history.Size() == TelemetryHistoryCapacity,
            "ring buffer remains bounded at fixed capacity");
    Require(history.Accepted() == static_cast<std::uint64_t>(total),
            "accepted counter retains full lifetime source count");
    const auto* oldest = history.OldestFirst(0);
    const auto* newest = history.NewestFirst(0);
    Require(oldest && newest &&
            newest->Source.Cars.front().Identity.Frame ==
                1000u + static_cast<std::uint64_t>(total - 1),
            "newest frame remains latest source observation");
    Require(oldest->Source.Cars.front().Identity.Frame ==
                newest->Source.Cars.front().Identity.Frame -
                TelemetryHistoryCapacity + 1,
            "oldest frame advances when bounded buffer wraps");
    Require(history.OldestFirst(history.Size()) == nullptr &&
            history.NewestFirst(history.Size()) == nullptr,
            "out-of-range history query returns null");
}

static void FindAndClockSampling()
{
    auto history = BuildStableHistory(30);
    const auto* tenth = history.OldestFirst(10);
    Require(tenth != nullptr, "history contains tenth frame");
    const std::uint64_t frameNumber = tenth->Source.Cars.front().Identity.Frame;
    Require(history.FindFrame(frameNumber) == tenth,
            "frame-number lookup returns stored reviewed frame");
    Require(history.FindFrame(9999999u) == nullptr,
            "missing frame-number lookup returns null");
    const double firstClock = history.OldestFirst(0)->Source.PhysicsClockSeconds;
    const double secondClock = history.OldestFirst(1)->Source.PhysicsClockSeconds;
    const double midpoint = (firstClock + secondClock) * 0.5;
    const auto sample = history.SampleAtClock(midpoint);
    Require(sample.has_value() && sample->Valid && sample->Interpolated &&
            std::abs(sample->Alpha - 0.5) < 1.0e-6,
            "history interpolates requested clock between source frames");
    const auto direct = history.SampleAtClock(firstClock);
    Require(direct.has_value() && direct->Valid && !direct->Interpolated,
            "exact stored clock returns direct replay sample");
    Require(!history.SampleAtClock(firstClock - 1.0).has_value(),
            "clock before retained history is rejected");
    Require(!history.SampleAtClock(history.NewestFirst(0)->Source.PhysicsClockSeconds + 1.0).has_value(),
            "clock after retained history is rejected");
}

static void Windows()
{
    auto history = BuildStableHistory(50);
    const auto whole = history.WholeWindow();
    Require(whole.Valid && whole.FrameCount == 50 &&
            whole.EndFrame == whole.BeginFrame + 49,
            "whole history window covers all retained continuous frames");
    const auto subset = history.WindowByIndices(10, 20);
    Require(subset.Valid && subset.FrameCount == 11 &&
            subset.BeginFrame == whole.BeginFrame + 10,
            "index window preserves inclusive endpoints");
    Require(!history.WindowByIndices(20, 10).Valid,
            "reversed index window rejected");
    Require(!history.WindowByIndices(0, 1000).Valid,
            "index window outside retained history rejected");
    const auto* begin = history.OldestFirst(15);
    const auto* end = history.OldestFirst(25);
    Require(begin && end, "clock window source frames exist");
    const auto clockWindow = history.WindowByClock(
        begin->Source.PhysicsClockSeconds,
        end->Source.PhysicsClockSeconds);
    Require(clockWindow.Valid && clockWindow.FrameCount == 11 &&
            clockWindow.BeginFrame == begin->Source.Cars.front().Identity.Frame &&
            clockWindow.EndFrame == end->Source.Cars.front().Identity.Frame,
            "clock window resolves inclusive retained source frames");
    Require(!history.WindowByClock(20.0, 10.0).Valid,
            "reversed clock window rejected");
}

static void CarStatistics()
{
    auto history = BuildStableHistory(40);
    const auto window = history.WholeWindow();
    const auto car = history.AnalyzeCar(0, window);
    Require(car.Valid && car.Slot == 0 && car.Actor == 90000u &&
            car.Frames == 40,
            "car history statistics retain slot and source actor identity");
    Require(car.DurationSeconds > 3.8 && car.DurationSeconds < 4.0,
            "car duration uses physical inter-frame time");
    Require(car.MeasuredTravelCm > 12000.0 &&
            car.TrackProgressCm > 12000.0,
            "car statistics aggregate measured travel and track progress");
    Require(car.MeanSpeedCmS > 3200.0 && car.MeanSpeedCmS < 3400.0 &&
            car.MaximumSpeedCmS >= car.MinimumSpeedCmS,
            "car statistics aggregate stable source speed");
    Require(car.MeanAccelerationCmS2 < 1.0e-6 &&
            car.MaximumAccelerationCmS2 < 1.0e-6,
            "constant-velocity fixture has no invented acceleration");
    Require(car.MeanThrottle > 0.50 && car.MeanThrottle < 0.65 &&
            car.MeanBrake < 1.0e-9,
            "car statistics aggregate measured controls without changing them");
    Require(car.OriginalPhysicsOnly,
            "car history is certified from original physical evidence");
    Require(!history.AnalyzeCar(-1, window).Valid &&
            !history.AnalyzeCar(FleetSize, window).Valid,
            "invalid car slots are rejected");
}

static void PairStatistics()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}), "pair statistics history configures");
    auto frame = MakeFollowingRiskFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "pair statistics first frame accepted");
    for (int index = 0; index < 12; ++index)
    {
        Advance(frame);
        NormalizeTrackDistance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "pair statistics continuous frame accepted");
    }
    const auto window = history.WholeWindow();
    const auto pair = history.AnalyzePair(0, 1, window);
    Require(pair.Valid && pair.FirstActor == 90000u &&
            pair.SecondActor == 90001u && pair.StableIdentity,
            "pair statistics retain stable physical identities");
    Require(pair.FollowingWarningFrames > 0 &&
            pair.FollowingWarningSeconds > 0.0,
            "pair statistics accumulate following-risk duration");
    Require(pair.MeanClosingSpeedCmS > 0.0 &&
            pair.MinimumCenterDistanceCm > 0.0,
            "pair statistics preserve measured relative motion");
    Require(!history.AnalyzePair(1, 1, window).Valid,
            "same-slot pair analysis rejected");
}

static void FleetStatistics()
{
    auto history = BuildStableHistory(35);
    const auto window = history.WholeWindow();
    const auto fleet = history.AnalyzeFleet(window);
    Require(fleet.Valid && fleet.Frames == 35 &&
            fleet.Cars[0].Valid && fleet.Cars[5].Valid,
            "fleet history aggregates all six physical cars");
    for (const auto& pair : fleet.Pairs)
    {
        Require(pair.Valid && pair.StableIdentity,
                "fleet history aggregates all fifteen stable pairs");
    }
    Require(fleet.OfficialRaceStateUntouched && fleet.EngineControlUntouched,
            "fleet history remains read-only with respect to race authority");
    Require(fleet.MeanFleetSpeedCmS > 0.0 &&
            fleet.MaximumFleetSpeedCmS >= fleet.MeanFleetSpeedCmS,
            "fleet history reports source speed envelope");
    Require(fleet.MinimumConfidence >= 0.99,
            "fleet history reports minimum physical sensor confidence");
}

static_assert(sizeof(PhysicalRaceTelemetryHistory) < 1024,
              "The telemetry history ring must remain off the Windows stack");

static void HeapBackedHistoryCopiesMovesAndResets()
{
    auto original = BuildStableHistory(12);
    const auto* originalLatest = original.NewestFirst(0);
    Require(originalLatest != nullptr, "original history has a latest frame");

    PhysicalRaceTelemetryHistory copied = original;
    Require(copied.Size() == original.Size() &&
            copied.NewestFirst(0) != originalLatest &&
            copied.NewestFirst(0)->Source.Cars[0].Identity.Frame ==
                originalLatest->Source.Cars[0].Identity.Frame,
            "history copy owns independent frame storage");

    auto next = copied.NewestFirst(0)->Source;
    Advance(next);
    Require(copied.Append(next) == HistoryFault::None,
            "copied history accepts a new independent frame");
    Require(original.Size() == 12 && copied.Size() == 13,
            "modifying a copied history does not mutate the original");

    PhysicalRaceTelemetryHistory moved = std::move(copied);
    Require(moved.Size() == 13 && moved.NewestFirst(0) &&
            moved.NewestFirst(0)->Source.Cars[0].Identity.Frame ==
                next.Cars[0].Identity.Frame,
            "moved history preserves its frame data");
    Require(copied.Empty() && copied.OldestFirst(0) == nullptr &&
            copied.Append(MakeFrame()) == HistoryFault::InvalidSettings,
            "moved-from ring remains safe and rejects use before configuration");
    Require(copied.Configure({}) &&
            copied.Append(MakeFrame()) == HistoryFault::None,
            "moved-from ring safely rehydrates through configuration");

    PhysicalRaceTelemetryHistory assigned;
    assigned = std::move(moved);
    Require(assigned.Size() == 13 && moved.Empty(),
            "move assignment transfers the ring and empties its source");
    Require(moved.Configure({}) &&
            moved.Append(MakeFrame()) == HistoryFault::None,
            "move-assigned source can reconfigure and accept a new frame");
    auto* const sameHistory = &assigned;
    assigned = std::move(*sameHistory);
    Require(assigned.Size() == 13,
            "self-move assignment preserves existing frame history");

    assigned.Reset();
    Require(assigned.Empty() && original.Size() == 12,
            "reset clears only the moved history");
    Require(assigned.Append(MakeFrame()) == HistoryFault::None,
            "reset history reuses heap-backed storage");
}

static void MultipleConcurrentHistoryObjects()
{
    // Multiple simultaneously live histories must not consume the
    // Windows default thread stack merely by declaring their objects.
    std::array<PhysicalRaceTelemetryHistory, 8> histories{};
    const auto frame = MakeFrame();
    for (auto& history : histories)
    {
        Require(history.Configure({}), "each heap-backed ring configures");
        Require(history.Append(frame) == HistoryFault::None,
                "each independent ring accepts its first source frame");
    }
    histories.front().Reset();
    Require(histories.front().Empty(),
            "reset clears only the selected bounded history");
    for (std::size_t index = 1; index < histories.size(); ++index)
    {
        Require(histories[index].Size() == 1 &&
                histories[index].NewestFirst(0) != nullptr,
                "other simultaneously live history rings remain intact");
    }
}

int main()
{
    ConfigureAndReset();
    AppendFaults();
    BoundedRingBuffer();
    FindAndClockSampling();
    Windows();
    CarStatistics();
    PairStatistics();
    FleetStatistics();
    HeapBackedHistoryCopiesMovesAndResets();
    MultipleConcurrentHistoryObjects();
    std::cout << "PhysicalRaceTelemetryHistory OK\n";
}
